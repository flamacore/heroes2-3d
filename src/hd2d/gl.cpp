#include "gl.h"
#include <algorithm>
#include <map>
#include <set>
namespace hd {

namespace hdgl {
#define X( TYPE, NAME ) PFNGL##TYPE##PROC gl##NAME;
HD_GL( X )
#undef X
}
bool g_es, g_gl_failed;
static std::set<std::string> s_ext;
static std::vector<uint8_t> s_kind; // by texture: 0 2D, 1 array, 2 3D
static const GLenum KIND[3] = { GL_TEXTURE_2D, GL_TEXTURE_2D_ARRAY, GL_TEXTURE_3D };
constexpr GLuint SPARE = 31; // the unit for changes

static void* (*s_get)(const char*);
void* gl_function(const char* name) { return s_get ? s_get(name) : nullptr; }
bool gl_extension(const char* name) { return s_ext.count(name) != 0; }
bool gl_init(void* (*get)(const char*))
{
	s_get = get;
#define X( TYPE, NAME ) if (!(gl##NAME = (PFNGL##TYPE##PROC)get("gl" #NAME))) { logf("OpenGL: no gl" #NAME); return false; }
	HD_GL( X )
#undef X
	const char *v = (const char*)glGetString(GL_VERSION), *card = (const char*)glGetString(GL_RENDERER);
	if (!v || !card) return false;
	g_es = strstr(v, "OpenGL ES") != nullptr;
	GLint major = 0, minor = 0, n = 0, bufs = 0;
	glGetIntegerv(GL_MAJOR_VERSION, &major), glGetIntegerv(GL_MINOR_VERSION, &minor), glGetIntegerv(GL_NUM_EXTENSIONS, &n), glGetIntegerv(GL_MAX_DRAW_BUFFERS, &bufs);
	s_ext.clear();
	for (int i = 0; i < n; i++) s_ext.insert((const char*)glGetStringi(GL_EXTENSIONS, i));
	logf("OpenGL %s on %s, %d colour buffers", v, card, bufs);
	if (major * 10 + minor < (g_es ? 32 : 41)) { logf("too old: OpenGL 4.1 or OpenGL ES 3.2 is needed"); return false; }
	if (bufs < 7) { logf("too few colour buffers"); return false; }
	if (g_es && !gl_extension("GL_EXT_float_blend")) { logf("GL_EXT_float_blend is needed"); return false; }
	while (glGetError()) {}
	return true;
}

static GLenum kind(GLuint t) { return KIND[t < s_kind.size() ? s_kind[t] : 0]; }
static GLenum spare(GLuint t) { glActiveTexture(GL_TEXTURE0 + SPARE); const GLenum k = kind(t); glBindTexture(k, t); return k; }
void glCreateTextures(GLenum target, GLsizei n, GLuint* t)
{
	glGenTextures(n, t);
	for (int i = 0; i < n; i++) {
		if (t[i] >= s_kind.size()) s_kind.resize(t[i] + 64);
		s_kind[t[i]] = target == GL_TEXTURE_2D ? 0 : target == GL_TEXTURE_2D_ARRAY ? 1 : 2;
	}
}
void glBindTextureUnit(GLuint unit, GLuint t) { glActiveTexture(GL_TEXTURE0 + unit), glBindTexture(kind(t), t); }
void glTextureStorage2D(GLuint t, GLsizei levels, GLenum f, GLsizei w, GLsizei h) { glTexStorage2D(spare(t), levels, f, w, h); }
void glTextureStorage3D(GLuint t, GLsizei levels, GLenum f, GLsizei w, GLsizei h, GLsizei d) { glTexStorage3D(spare(t), levels, f, w, h, d); }
void glTextureSubImage2D(GLuint t, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum type, const void* px) { glTexSubImage2D(spare(t), level, x, y, w, h, f, type, px); }
void glTextureSubImage3D(GLuint t, GLint level, GLint x, GLint y, GLint z, GLsizei w, GLsizei h, GLsizei d, GLenum f, GLenum type, const void* px) { glTexSubImage3D(spare(t), level, x, y, z, w, h, d, f, type, px); }
void glTextureParameteri(GLuint t, GLenum p, GLint v) { glTexParameteri(spare(t), p, v); }
void glTextureParameterf(GLuint t, GLenum p, GLfloat v)
{
	if (p == GL_TEXTURE_MAX_ANISOTROPY && !gl_extension("GL_EXT_texture_filter_anisotropic") && !gl_extension("GL_ARB_texture_filter_anisotropic")) return;
	glTexParameterf(spare(t), p, v);
}
void glTextureParameterfv(GLuint t, GLenum p, const GLfloat* v) { glTexParameterfv(spare(t), p, v); }
void glGenerateTextureMipmap(GLuint t) { glGenerateMipmap(spare(t)); }
void glNamedBufferData(GLuint b, GLsizeiptr n, const void* p, GLenum use) { glBindBuffer(GL_COPY_WRITE_BUFFER, b), glBufferData(GL_COPY_WRITE_BUFFER, n, p, use); }
void glNamedBufferSubData(GLuint b, GLintptr at, GLsizeiptr n, const void* p) { glBindBuffer(GL_COPY_WRITE_BUFFER, b), glBufferSubData(GL_COPY_WRITE_BUFFER, at, n, p); }
void glNamedFramebufferTexture(GLuint f, GLenum at, GLuint t) { glBindFramebuffer(GL_FRAMEBUFFER, f), glFramebufferTexture2D(GL_FRAMEBUFFER, at, GL_TEXTURE_2D, t, 0); }
void glNamedFramebufferDrawBuffers(GLuint f, int n)
{
	GLenum b[8];
	for (int i = 0; i < 8; i++) b[i] = GL_COLOR_ATTACHMENT0 + i;
	glBindFramebuffer(GL_FRAMEBUFFER, f), glDrawBuffers(n, b);
}
void glClearNamedFramebufferfv(GLuint f, GLenum what, GLint i, const float* v) { glBindFramebuffer(GL_FRAMEBUFFER, f), glClearBufferfv(what, i, v); }

GLuint gl_texture(GLenum kind, GLenum fmt, int w, int h, int n, int levels)
{
	GLuint t;
	while (glGetError()) {}
	glCreateTextures(kind, 1, &t);
	if (kind == GL_TEXTURE_2D) glTextureStorage2D(t, levels, fmt, w, h); else glTextureStorage3D(t, levels, fmt, w, h, n);
	if (const GLenum e = glGetError()) {
		logf("no texture of %d x %d x %d (%04x): %04x", w, h, n, fmt, e);
		glDeleteTextures(1, &t);
		return 0;
	}
	return t;
}

void Target::resize(int nw, int nh)
{
	if (nw == w && nh == h && fbo) return;
	w = nw, h = nh;
	if (!fbo) glGenFramebuffers(1, &fbo);
	else glDeleteTextures(n, tex), glDeleteTextures(1, &depth);
	auto make = [&](GLuint& t, GLenum f, GLint filter, GLenum at) {
		if (g_es && (f == GL_RG32F || f == GL_R32F || f == GL_RGBA32F) && !gl_extension("GL_OES_texture_float_linear")) filter = GL_NEAREST;
		t = gl_texture(GL_TEXTURE_2D, f, w, h);
		glTextureParameteri(t, GL_TEXTURE_MIN_FILTER, filter), glTextureParameteri(t, GL_TEXTURE_MAG_FILTER, filter);
		glTextureParameteri(t, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTextureParameteri(t, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glNamedFramebufferTexture(fbo, at, t);
	};
	for (int i = 0; i < n; i++) make(tex[i], fmt[i], GL_LINEAR, GL_COLOR_ATTACHMENT0 + i);
	if (depth_fmt) make(depth, depth_fmt, GL_NEAREST, GL_DEPTH_ATTACHMENT);
	glNamedFramebufferDrawBuffers(fbo, n);
	if (const GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER); st != GL_FRAMEBUFFER_COMPLETE) logf("framebuffer incomplete %04x (%dx%d)", st, w, h);
}

// Takes "layout(binding = N)" off the samplers, which OpenGL 4.1 doesn't know, and keeps who gets which unit.
static std::string take_units(std::string s, std::vector<std::pair<std::string, int>>& units)
{
	static const std::string MARK = "layout(binding = ";
	for (size_t a = 0; (a = s.find(MARK, a)) != std::string::npos;) {
		const size_t end = s.find(") uniform ", a), stop = s.find(';', a);
		const size_t name = s.find_last_of(' ', stop) + 1;
		units.emplace_back(s.substr(name, stop - name), atoi(s.c_str() + a + MARK.size()));
		s.erase(a, end + 2 - a);
	}
	return s;
}
GLuint gl_program(const char* name, std::initializer_list<std::pair<GLenum, std::string>> stages)
{
	static const std::string OLD = "#version 460 core\n";
	const std::string head = std::string(g_es ? "#version 320 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler3D;\n"
		"precision highp sampler2DArray;\nprecision highp sampler2DShadow;\nprecision highp usampler2D;\n" : "#version 410 core\n") + (g_mobile ? "#define MOBILE\n" : "");
	const GLuint p = glCreateProgram();
	std::vector<GLuint> sh;
	std::vector<std::pair<std::string, int>> units;
	char log[4096];
	GLint ok;
	for (auto& st : stages) {
		const GLuint s = glCreateShader(st.first);
		const std::string text = head + take_units(st.second.compare(0, OLD.size(), OLD) ? st.second : st.second.substr(OLD.size()), units);
#ifdef HD2D_TEST
		if (const char* dir = getenv("HD2D_GLSL")) { // (tests: the texts, for tools that check them)
			static std::map<std::string, int> before; // (the same name with another filter in it)
			std::string file = name + std::string(st.first == GL_VERTEX_SHADER ? ".vert" : ".frag");
			if (const int n = before[file]++) file.insert(file.size() - 5, "~" + std::to_string(n));
			file = dir + file;
			if (FILE* f = fopen(file.c_str(), "wb")) fwrite(text.data() + head.size(), 1, text.size() - head.size(), f), fclose(f);
		}
#endif
		const char* src = text.c_str();
		glShaderSource(s, 1, &src, nullptr);
		glCompileShader(s);
		glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
		if (!ok) glGetShaderInfoLog(s, sizeof log, nullptr, log), logf("shader %s (stage %x) failed:\n%s", name, st.first, log);
		glAttachShader(p, s);
		sh.push_back(s);
	}
	glLinkProgram(p);
	glGetProgramiv(p, GL_LINK_STATUS, &ok);
	for (GLuint s : sh) glDeleteShader(s);
	if (!ok) {
		glGetProgramInfoLog(p, sizeof log, nullptr, log);
		logf("program %s link failed:\n%s", name, log);
		glDeleteProgram(p);
		g_gl_failed = true;
		return 0;
	}
	glUseProgram(p);
	for (auto& u : units) glUniform1i(L(p, u.first.c_str()), u.second);
	return p;
}

void gl_read(GLuint tex, int layer, int w, int h, void* rgba, bool floats)
{
	static GLuint fbo;
	if (!fbo) glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	if (layer < 0) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
	else glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, tex, 0, layer);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, w, h, GL_RGBA, floats ? GL_FLOAT : GL_UNSIGNED_BYTE, rgba);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
}
