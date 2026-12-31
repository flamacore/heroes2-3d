// OpenGL: only what both 4.1 and ES 3.2 have, by its names, so that all systems go the same way (4.1 is the last one of macOS,
// ES 3.2 that of phones). And helpers with the names and the meaning of the calls that work without binding, which neither has.
#pragma once
#include "hd2d.h"
#include <initializer_list>
#include <utility>
#define GL_GLES_PROTOTYPES 0
#include <GLES3/gl32.h>
#define HD_GL( X ) \
	X(ACTIVETEXTURE, ActiveTexture) X(ATTACHSHADER, AttachShader) X(BEGINQUERY, BeginQuery) X(BINDBUFFER, BindBuffer) X(BINDFRAMEBUFFER, BindFramebuffer) \
	X(BINDSAMPLER, BindSampler) X(BINDTEXTURE, BindTexture) X(BINDVERTEXARRAY, BindVertexArray) X(BLENDFUNC, BlendFunc) X(BLENDFUNCSEPARATE, BlendFuncSeparate) \
	X(BLITFRAMEBUFFER, BlitFramebuffer) X(BUFFERDATA, BufferData) X(BUFFERSUBDATA, BufferSubData) X(CHECKFRAMEBUFFERSTATUS, CheckFramebufferStatus) \
	X(CLEARBUFFERFV, ClearBufferfv) X(COMPILESHADER, CompileShader) X(CREATEPROGRAM, CreateProgram) X(CREATESHADER, CreateShader) X(DELETEBUFFERS, DeleteBuffers) \
	X(DELETEFRAMEBUFFERS, DeleteFramebuffers) X(DELETEPROGRAM, DeleteProgram) X(DELETESHADER, DeleteShader) X(DELETETEXTURES, DeleteTextures) X(DEPTHFUNC, DepthFunc) \
	X(DEPTHMASK, DepthMask) X(DISABLE, Disable) X(DRAWARRAYS, DrawArrays) X(DRAWARRAYSINSTANCED, DrawArraysInstanced) X(DRAWBUFFERS, DrawBuffers) \
	X(DRAWELEMENTSINSTANCED, DrawElementsInstanced) X(ENABLE, Enable) X(ENABLEVERTEXATTRIBARRAY, EnableVertexAttribArray) X(ENDQUERY, EndQuery) X(FINISH, Finish) \
	X(FLUSH, Flush) X(FRAMEBUFFERTEXTURE2D, FramebufferTexture2D) X(FRAMEBUFFERTEXTURELAYER, FramebufferTextureLayer) X(GENBUFFERS, GenBuffers) \
	X(GENFRAMEBUFFERS, GenFramebuffers) X(GENQUERIES, GenQueries) X(GENSAMPLERS, GenSamplers) X(GENTEXTURES, GenTextures) X(GENVERTEXARRAYS, GenVertexArrays) \
	X(GENERATEMIPMAP, GenerateMipmap) X(GETERROR, GetError) X(GETINTEGERV, GetIntegerv) X(GETPROGRAMINFOLOG, GetProgramInfoLog) X(GETPROGRAMIV, GetProgramiv) \
	X(GETQUERYOBJECTUIV, GetQueryObjectuiv) X(GETSHADERINFOLOG, GetShaderInfoLog) X(GETSHADERIV, GetShaderiv) X(GETSTRING, GetString) X(GETSTRINGI, GetStringi) \
	X(GETUNIFORMLOCATION, GetUniformLocation) X(LINKPROGRAM, LinkProgram) X(PIXELSTOREI, PixelStorei) X(POLYGONOFFSET, PolygonOffset) X(READBUFFER, ReadBuffer) X(READPIXELS, ReadPixels) \
	X(SAMPLERPARAMETERI, SamplerParameteri) X(SHADERSOURCE, ShaderSource) X(TEXPARAMETERF, TexParameterf) X(TEXPARAMETERFV, TexParameterfv) X(TEXPARAMETERI, TexParameteri) \
	X(TEXSTORAGE2D, TexStorage2D) X(TEXSTORAGE3D, TexStorage3D) X(TEXSUBIMAGE2D, TexSubImage2D) X(TEXSUBIMAGE3D, TexSubImage3D) X(UNIFORM1F, Uniform1f) \
	X(UNIFORM1I, Uniform1i) X(UNIFORM2F, Uniform2f) X(UNIFORM2FV, Uniform2fv) X(UNIFORM3F, Uniform3f) X(UNIFORM4F, Uniform4f) X(UNIFORM4FV, Uniform4fv) \
	X(UNIFORM2I, Uniform2i) X(UNIFORM3IV, Uniform3iv) X(UNIFORM4I, Uniform4i) X(UNIFORM4IV, Uniform4iv) X(UNIFORMMATRIX4FV, UniformMatrix4fv) X(USEPROGRAM, UseProgram) X(VERTEXATTRIBDIVISOR, VertexAttribDivisor) \
	X(VERTEXATTRIBPOINTER, VertexAttribPointer) X(VIEWPORT, Viewport)
namespace hd {
namespace hdgl {
#define X( TYPE, NAME ) extern PFNGL##TYPE##PROC gl##NAME;
HD_GL( X )
#undef X
}
using namespace hdgl;

// Our context is current; get finds a function by its name. false: it is too old, why is in the log
bool gl_init(void* (*get)(const char*));
void* gl_function(const char* name);
bool gl_extension(const char* name);
extern bool g_es; // OpenGL ES

// Textures keep what they are (2D, array, 3D) from the start. A change binds one to a unit that nothing else uses.
void glCreateTextures(GLenum target, GLsizei n, GLuint* t);
void glBindTextureUnit(GLuint unit, GLuint t);
void glTextureStorage2D(GLuint t, GLsizei levels, GLenum f, GLsizei w, GLsizei h);
void glTextureStorage3D(GLuint t, GLsizei levels, GLenum f, GLsizei w, GLsizei h, GLsizei d);
void glTextureSubImage2D(GLuint t, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum type, const void* px);
void glTextureSubImage3D(GLuint t, GLint level, GLint x, GLint y, GLint z, GLsizei w, GLsizei h, GLsizei d, GLenum f, GLenum type, const void* px);
void glTextureParameteri(GLuint t, GLenum p, GLint v);
void glTextureParameterf(GLuint t, GLenum p, GLfloat v);
void glTextureParameterfv(GLuint t, GLenum p, const GLfloat* v);
void glGenerateTextureMipmap(GLuint t);
// Buffers: through the copy target, which nothing else goes by
void glNamedBufferData(GLuint b, GLsizeiptr n, const void* p, GLenum use);
void glNamedBufferSubData(GLuint b, GLintptr at, GLsizeiptr n, const void* p);
// Framebuffers: these leave it bound
void glNamedFramebufferTexture(GLuint f, GLenum at, GLuint t);
void glNamedFramebufferDrawBuffers(GLuint f, int n); // the first n colours
void glClearNamedFramebufferfv(GLuint f, GLenum what, GLint i, const float* v);

#ifndef GL_RGBA16
#define GL_RGBA16 0x805B
#endif
#ifndef GL_R16
#define GL_R16 0x822A
#endif
#ifndef GL_TEXTURE_MAX_ANISOTROPY
#define GL_TEXTURE_MAX_ANISOTROPY 0x84FE
#endif
#ifndef GL_TIME_ELAPSED
#define GL_TIME_ELAPSED 0x88BF
#endif

struct Target {
	GLuint fbo = 0, tex[8] = {}, depth = 0;
	GLenum fmt[8] = {}, depth_fmt = 0;
	int n = 0, w = 0, h = 0;
	void resize(int w, int h);
};
GLuint gl_texture(GLenum kind, GLenum fmt, int w, int h, int n = 1, int levels = 1); // with its room; 0: there was none
// A shader's text may start with #version and name units (layout(binding = 1)): both are done here, for each kind of OpenGL.
GLuint gl_program(const char* name, std::initializer_list<std::pair<GLenum, std::string>> stages);
extern bool g_gl_failed; // one of them didn't work: this is not the place for us
void gl_read(GLuint tex, int layer, int w, int h, void* rgba, bool floats); // rows as they are; layer -1: it has none
inline GLint L(GLuint p, const char* n) { return glGetUniformLocation(p, n); }
}
