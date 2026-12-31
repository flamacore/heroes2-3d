#include "gfx.h"
#include <SDL.h>
#ifdef _WIN32
#include "win.h"
#endif
#include "scene_shaders.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <deque>
#include <functional>
#include <future>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>
namespace hd {

static SDL_Thread* s_thread;
static std::promise<bool> s_ready;
static std::promise<void> s_done;
static std::atomic<bool> s_stop;

int g_out_w = 1920, g_out_h = 1080, g_out_x, g_out_y;
static std::atomic<bool> s_active{ true };
void gfx_active(bool active) { s_active = active; }

static GLuint s_vao, s_present, s_ui;
static int s_uiw, s_uih;
static Target s_final, s_small, s_mid;
struct Dump {
	std::string path;
	int what;
	std::shared_ptr<std::promise<void>> done;
};
static std::mutex s_dump_mx;
static std::deque<Dump> s_dumps;
// Render thread only. Bound the total size of readbacks waiting for compression.
struct PendingPng { size_t bytes; std::function<void()> write; };
static std::deque<PendingPng> s_pngs;
static size_t s_pendingBytes;

// the game's picture, over the 3D map where the key colour is
static const char* PRESENT_VS = R"(#version 460 core
out vec2 v_uv;
void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); v_uv = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }
)";
static const char* PRESENT_UI = R"(#version 460 core
in vec2 v_uv;
uniform bool u_text;
layout(binding = 0) uniform sampler2D u_ui;
layout(binding = 2) uniform sampler2D u_world;
uniform vec4 u_p;    // interface size, has the map, bare
uniform vec4 u_hole[9]; // parts of the interface left out (game pixels, from the top)
uniform int u_holes;
uniform vec4 u_rect; // the map's place in the window (uv, from the top): offset, scale
out vec4 o;
vec4 texel(ivec2 p) // premultiplied
{
	vec3 c = texelFetch(u_ui, clamp(p, ivec2(0), ivec2(u_p.xy) - 1), 0).bgr; // (it comes with blue first)
	if (u_p.z > 0.5 && c.g == 0.0 && c.r == c.b && c.r > 0.0) return vec4(0.0, 0.0, 0.0, 1.0 - c.r); // the key; darker: a shadow over it
	return vec4(c, 1.0);
}
#define ART(p) texel(p)
)";
static const char* PRESENT_FS = R"(
void main()
{
	vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y), m = (uv - u_rect.xy) / u_rect.zw;
	vec3 w = vec3(0.0);
	if (u_p.z > 0.5 && all(greaterThanEqual(m, vec2(0.0))) && all(lessThan(m, vec2(1.0)))) w = texture(u_world, vec2(m.x, 1.0 - m.y)).rgb;
	if (u_p.w > 0.5) { o = vec4(w, 1.0); return; }
	// sharp bilinear: texels keep their shape, their edges are one window pixel wide
	vec2 q = uv * u_p.xy - 0.5, f = fract(q);
	vec2 s = max(1.0 / max(fwidth(q), vec2(1e-4)), 1.0);
	f = clamp((f - 0.5) * s + 0.5, 0.0, 1.0);
	ivec2 b = ivec2(floor(q));
	vec4 c = mix(mix(texel(b), texel(b + ivec2(1, 0)), f.x), mix(texel(b + ivec2(0, 1)), texel(b + ivec2(1, 1)), f.x), f.y);
	// Game text is already baked into the interface. Reconstruct diagonals only on opaque UI,
	// retaining the original key colour coverage along the 3D viewport and dialog shadows.
	if (u_text && c.a > 0.999 && min(s.x, s.y) > 1.01) {
		vec4 detail = enlarge(q + 0.5);
		if (detail.a > 0.999) c.rgb = mix(c.rgb, detail.rgb, 0.8);
	}
	for (int i = 0; i < u_holes; i++) if (all(greaterThanEqual(uv * u_p.xy, u_hole[i].xy)) && all(lessThan(uv * u_p.xy, u_hole[i].zw))) c = vec4(0.0);
	o = vec4(w * (1.0 - c.a) + c.rgb, 1.0);
}
)";
static void take_picture(const uint32_t* px, int w, int h) // (the recorder's lock is held)
{
	if (w != s_uiw || h != s_uih) {
		glDeleteTextures(1, &s_ui);
		s_ui = gl_texture(GL_TEXTURE_2D, GL_RGBA8, s_uiw = w, s_uih = h);
	}
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glTextureSubImage2D(s_ui, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
}

static void save_png(GLuint tex, int w, int h, const char* path, int mode, bool async = false) // 0 colour (rows bottom up), 1 normal, 2 depth, 3 upright
{
	const size_t n = (size_t)w * h;
	std::vector<uint8_t> out(n * 3);
	auto row = [&](size_t i) { const size_t y = i / w; return (mode == 3 ? y : h - 1 - y) * w + i % w; };
	if (mode) {
		std::vector<float> px(n * 4);
		gl_read(tex, -1, w, h, px.data(), true);
		for (size_t i = 0; i < n; i++) {
			const float* p = &px[row(i) * 4];
			float v[3] = { p[0], p[1], p[2] };
			if (mode == 1) for (float& c : v) c = c * 0.5f + 0.5f;
			if (mode == 2) v[0] = v[1] = v[0] > 0 ? fmodf(v[0] / 500.f, 1.f) : 0, v[2] = p[1] / 9.f;
			for (int k = 0; k < 3; k++) out[i * 3 + k] = (uint8_t)std::clamp(v[k] * 255.f + 0.5f, 0.f, 255.f);
		}
	} else {
		std::vector<uint8_t> px(n * 4);
		gl_read(tex, -1, w, h, px.data(), false);
		for (size_t i = 0; i < n; i++) memcpy(&out[i * 3], &px[row(i) * 4], 3);
	}
	if (strstr(path, ".bmp")) { stbi_write_bmp(path, w, h, 3, out.data()); return; } // (tests: at once)
	const size_t bufferSize = out.size();
	auto write = [w, h, p = std::string(path), out = std::move(out), async] {
		int bytes = 0;
		auto png = stbi_write_png_to_mem(out.data(), w * 3, w, h, 3, &bytes);
		FILE* file = png ? fopen(p.c_str(), async ? "wbx" : "wb") : nullptr;
		bool ok = file && fwrite(png, 1, bytes, file) == (size_t)bytes;
		if (file && fclose(file)) ok = false;
		STBIW_FREE(png);
		logf(ok ? "Saved %s" : "Failed to write %s", p.c_str());
	};
	if (async) {
		s_pendingBytes += bufferSize;
		s_pngs.push_back({ bufferSize, std::move(write) });
	}
	else write();
}

void gfx_dump(const char* path, int what, bool wait)
{
	auto done = wait ? std::make_shared<std::promise<void>>() : nullptr;
	{
		std::lock_guard<std::mutex> l(s_dump_mx);
		if (s_dumps.size() >= 32) { logf("Screenshot queue full: %s", path); return; }
		s_dumps.push_back({ path, what, done });
	}
	if (done && done->get_future().wait_for(std::chrono::seconds(g_test ? 60 : 20)) != std::future_status::ready)
		logf("dump timed out: %s", path);
}
bool g_bare; // (test) the map without the interface
static FILE* s_rec;
static int s_rec_left;
static double s_rec_step;
static std::atomic<double> s_rec_at{ 0 }, s_rec_off{ 0 }; // while it records, time goes on by one picture's length at each picture, for the game too
double test_clock(double real) { const double a = s_rec_at; return a ? a : real + s_rec_off; }
double test_skip(double s) { s_rec_off = s_rec_off + s; return now(); }
void gfx_record(const char* path, int n, float fps) // (test) the next n pictures, fps of them a second: w, h, then ms and RGB rows (bottom up) each
{
	std::lock_guard<std::mutex> l(s_dump_mx);
	if (s_rec || !(s_rec = fopen(path, "wb"))) return;
	s_rec_left = -n, s_rec_step = 1 / std::max(fps, 1.f), s_rec_at = now();
}
int gfx_recording() { std::lock_guard<std::mutex> l(s_dump_mx); return s_rec ? abs(s_rec_left) : 0; }
static void record_frame(int w, int h, double now) // (s_final is bound)
{
	std::lock_guard<std::mutex> l(s_dump_mx);
	if (!s_rec) return;
	static std::vector<uint8_t> px;
	if (s_rec_left < 0) { int32_t d[2] = { w, h }; fwrite(d, 4, 2, s_rec); s_rec_left = -s_rec_left; }
	px.resize((size_t)w * h * 4);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
	for (size_t i = 0; i < (size_t)w * h; i++) memmove(&px[i * 3], &px[i * 4], 3);
	px.resize((size_t)w * h * 3);
	const uint32_t ms = (uint32_t)(uint64_t)(now * 1000);
	fwrite(&ms, 4, 1, s_rec), fwrite(px.data(), 1, px.size(), s_rec);
	const double next = s_rec_at + s_rec_step;
	static double real; // (the game's own timers go on as always: never faster than those)
	const auto clock = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
	if (const double wait = real + s_rec_step - clock(); wait > 0 && wait <= s_rec_step) SDL_Delay((uint32_t)(wait * 1000));
	real = clock();
	if (--s_rec_left > 0) { s_rec_at = next; return; }
	fclose(s_rec), s_rec = nullptr;
	s_rec_at = 0, s_rec_off = 0, s_rec_off = next - hd::now();
}
static float gpuMs;
float world_gpu_ms(bool again) { const float ms = gpuMs; if (again) gpuMs = 0; return ms; }

static std::string s_dump_base;
static void save_layer(GLuint tex, int w, int h, const char* name, int mode)
{
	std::string p = s_dump_base;
	p.insert(p.size() - 4, std::string("_") + name);
	save_png(tex, w, h, p.c_str(), mode);
}

static std::atomic<bool> s_away;
static bool s_gone; // ... and nothing is drawn any more
static std::mutex s_away_mx;
static std::condition_variable s_away_cv;
void gfx_pause(bool away) // (returns when that is so)
{
	std::unique_lock<std::mutex> l(s_away_mx);
	s_away = away, s_away_cv.notify_all();
	if (away && s_thread) s_away_cv.wait_for(l, std::chrono::seconds(2), [] { return s_gone; });
}

// The FPS limits: the player's, a lower one while another program is in front, and minimized nothing is drawn.
// It counts from one start to the next, so drawing and V-sync are part of it. (Its own clock: a recording's runs differently.)
static void pace_frame()
{
#ifdef _WIN32
	static HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS); // (Windows 10 1803)
#endif
	static double next;
	for (;;) {
		if (s_away) {
			std::unique_lock<std::mutex> l(s_away_mx);
			context_pause(true), s_gone = true, s_away_cv.notify_all();
			s_away_cv.wait(l, [] { return !s_away || s_stop; });
			context_pause(false), s_gone = false;
		}
		if (!context_shown() && !s_stop) { SDL_Delay(50); continue; }
		const int back = s_active ? 0 : cfg.background_fps, limit = back && cfg.fps_limit ? std::min(back, cfg.fps_limit) : back + cfg.fps_limit;
		if (!limit) return;
		const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), period = 1. / limit, wait = next - t;
		if (wait <= 0 || wait > period) { next = (fabs(wait) > period ? t : next) + period; return; }
		const double part = std::min(wait, .02); // (in short steps: back in front it goes on at once)
#ifdef _WIN32
		LARGE_INTEGER due;
		due.QuadPart = -1 - (LONGLONG)(part * 1e7);
		if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, INFINITE);
		else SDL_Delay(1);
#else
		std::this_thread::sleep_for(std::chrono::duration<double>(part));
#endif
	}
}

void hd_prof(const char*);
static int render_thread(void*)
{
	const bool ok = context_create();
	s_ready.set_value(ok);
	if (!ok) return 0;
	context_vsync(g_test ? 0 : cfg.vsync);
	glGenVertexArrays(1, &s_vao);
	s_present = gl_program("present", { { GL_VERTEX_SHADER, PRESENT_VS }, { GL_FRAGMENT_SHADER, std::string(PRESENT_UI) + ENLARGE + PRESENT_FS } });
	hd_init();
	int fixed_w = 0, fixed_h = 0;
	if (const char* e = getenv("HD2D_SIZE")) sscanf(e, "%dx%d", &fixed_w, &fixed_h);
	std::shared_ptr<World> a, b; // the last two drawings of the map
	double t0 = 0, span = 0.05;
	stbi_write_png_compression_level = 4, stbi_write_force_png_filter = 1;
	std::future<void> writer;
	int frames = 0;
	double since = 0;
	uint32_t pic = 0;
	bool map = false;
	while (!s_stop) {
		pace_frame(); // (before the newest picture is taken)
		int pw, ph;
		const bool fresh = scene_picture(pic, pw, ph, map, take_picture);
		if (!s_ui) { SDL_Delay(5); continue; }
		const double now = hd::now();
		if (auto f = scene_latest(); f && f != b) {
			a = b ? b : f, b = f;
			if (a->map != b->map || a->z != b->z) a = b;
			span = std::clamp(b->t - a->t, 0.005, 0.25);
			t0 = now;
			hd_upload(*b);
		}
		hd_prof("new scene");
		int ww = 0, wh = 0;
		if (fixed_w) g_out_w = fixed_w, g_out_h = fixed_h;
		else if (context_size(ww, wh); ww > 0 && wh > 0) { const Box r = picture_in(ww, wh); g_out_x = r.left, g_out_y = r.top, g_out_w = r.right - r.left, g_out_h = r.bottom - r.top; }
		const int w = g_out_w, h = g_out_h;
		static double last = now;
		static float fps;
		const float dt = (float)std::clamp(now - last, 1e-4, .5);
		last = now, fps += (1 / dt - fps) * std::min(1.f, dt * 2);
		g_zoom += (cfg.zoom - g_zoom) * (1 - expf(-dt * 12));
		if (fabsf(g_zoom - cfg.zoom) < .001f) g_zoom = cfg.zoom;
		for (float BattleCam::*p : { &BattleCam::yaw, &BattleCam::pitch, &BattleCam::zoom, &BattleCam::x, &BattleCam::y }) g_bcam.*p += (g_bcam_to.*p - g_bcam.*p) * (1 - expf(-dt * 4.5f));
		static int vsync = cfg.vsync;
		if (!g_test && vsync != cfg.vsync) context_vsync(vsync = cfg.vsync);
		const bool show = map && b;
		if (!show && !fresh && !g_menu) SDL_Delay(4); // (nothing moves)
		GLuint world = 0;
		const float t = cfg.smooth ? (float)std::clamp((now - t0) / span, 0.0, 1.0) : 1.f;
		// Never wait for a GPU timestamp. Skip samples until the last one is ready.
		static GLuint timer;
		static bool pending;
		static const auto ns_of = (void (GL_APIENTRY*)(GLuint, GLenum, uint64_t*))(!g_es ? gl_function("glGetQueryObjectui64v") : gl_extension("GL_EXT_disjoint_timer_query") ? gl_function("glGetQueryObjectui64vEXT") : nullptr);
		const bool measure = show && ns_of && (cfg.perf_overlay || cfg.dynamic_fps);
		if (!measure) gpuMs = 0;
		if (measure && pending) {
			GLuint ready;
			glGetQueryObjectuiv(timer, GL_QUERY_RESULT_AVAILABLE, &ready);
			if (ready) {
				uint64_t ns;
				ns_of(timer, GL_QUERY_RESULT, &ns);
				if (ns && ns < 1000000000) gpuMs += (float(ns) * 1e-6f - gpuMs) * (gpuMs ? .1f : 1.f);
				pending = false;
			}
		}
		if (measure && !pending) {
			if (!timer) glGenQueries(1, &timer);
			glBeginQuery(GL_TIME_ELAPSED, timer);
		}
		if (show) world = hd_render(*a, *b, t, b->rw * w / s_uiw, b->rh * h / s_uih, now);
		if (measure && !pending) {
			glEndQuery(GL_TIME_ELAPSED);
			pending = true;
		}
		if (!s_final.n) s_final.fmt[s_final.n++] = GL_RGBA8;
		s_final.resize(w, h);
		glBindFramebuffer(GL_FRAMEBUFFER, s_final.fbo);
		glViewport(0, 0, w, h);
		glDisable(GL_DEPTH_TEST), glDisable(GL_BLEND);
		glUseProgram(s_present);
		glUniform1i(L(s_present, "u_text"), cfg.clear_text);
		glUniform1f(L(s_present, "u_crisp"), 0.45f);
		glUniform4f(L(s_present, "u_p"), s_uiw, s_uih, show, show && g_bare);
		if (show) glUniform4f(L(s_present, "u_rect"), (float)b->rx / s_uiw, (float)b->ry / s_uih, (float)b->rw / s_uiw, (float)b->rh / s_uih);
		glBindTextureUnit(0, s_ui), glBindTextureUnit(2, world);
		glBindVertexArray(s_vao);
		glUniform1i(L(s_present, "u_holes"), 0);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		hd_prof("over it");
		menu_frame(w, h, fps, show && !g_bare && b->battle ? b.get() : nullptr);
		// Capture bursts on successive frames, even if the encoder is still busy.
		// Above the memory budget defer readback, not the whole render loop.
		Dump dump{};
		if (s_pngs.empty() || s_pendingBytes + (size_t)w*h*3 <= (64u << 20)) {
			std::lock_guard<std::mutex> l(s_dump_mx);
			static int late;
			if (!s_dumps.empty() && (!s_dumps.front().done || t >= 1 || !show || ++late > 40)) {
				dump = std::move(s_dumps.front());
				s_dumps.pop_front();
				late = 0;
			}
		}
		if (!dump.path.empty()) {
			s_dump_base = dump.path;
			save_png(s_final.tex[0], w, h, dump.path.c_str(), 0, !dump.done);
			if (dump.what && show) hd_layers(save_layer);
			if (dump.done) dump.done->set_value();
		}
		if (!s_pngs.empty() && (!writer.valid() || writer.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
			auto& png = s_pngs.front();
			writer = std::async(std::launch::async, std::move(png.write));
			s_pendingBytes -= png.bytes;
			s_pngs.pop_front();
		}
		hd_prof("menu");
		if (g_test) record_frame(w, h, now);
		static const bool bench = getenv("HD2D_BENCH") != nullptr;
		static const bool unseen = g_test && !getenv("HD2D_SHOW");
		if (unseen) { glFinish(); if (!bench) SDL_Delay(4); }
		else {
			if (g_out_x || g_out_y) { float black[4] = {}; glClearNamedFramebufferfv(0, GL_COLOR, 0, black); }
			glBindFramebuffer(GL_READ_FRAMEBUFFER, s_final.fbo), glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
			glBlitFramebuffer(0, 0, w, h, g_out_x, g_out_y, g_out_x + w, g_out_y + h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
			context_swap();
		}
		frames++;
		if (now - since > (g_test ? 3 : 10)) {
			logf("%.0f frames/s", frames / (now - since));
			frames = 0, since = now;
		}
	}
	if (writer.valid()) writer.wait();
	context_drop();
	s_done.set_value();
	return 0;
}

// The game goes on with its flat picture. Why, it says once: the note stays beside our settings.
static bool too_old()
{
	const std::string note = g_own + "heroes2-3d-no-3d.txt";
	logf("OpenGL %s is not available: %s", g_mobile ? "ES 3.2" : "4.1", context_offer().c_str());
	if (FILE* f = fopen(note.c_str(), "r")) { fclose(f); return false; }
	const std::string text = std::string("The 3D picture needs OpenGL ") + (g_mobile ? "ES 3.2" : "4.1") + ". Here is: " + context_offer() + ". So the game starts with fheroes2's own flat picture.\n\n"
#ifdef _WIN32
		"Two graphics cards (most laptops): open Windows Settings > System > Display > Graphics, add fheroes2.exe and choose \"High performance\".\n\n"
#endif
		"A newer driver may help. If not, this graphics card is too old for the 3D picture.\n\nThis message comes only once.";
	if (FILE* f = fopen(note.c_str(), "w")) fputs(text.c_str(), f), fclose(f);
	if (!g_test) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, NAME, text.c_str(), g_window);
	return false;
}
bool gfx_start()
{
	if (!context_prepare()) return too_old();
	s_thread = SDL_CreateThreadWithStackSize(render_thread, "3D", 16 << 20, nullptr);
	if (s_thread && s_ready.get_future().get()) { remove((g_own + "heroes2-3d-no-3d.txt").c_str()); return true; }
	s_thread = nullptr;
	context_end();
	return too_old();
}
void gfx_stop() // before the window goes
{
	s_stop = true;
	if (!s_thread) return;
	{ std::lock_guard<std::mutex> l(s_away_mx); s_away_cv.notify_all(); }
	if (s_done.get_future().wait_for(std::chrono::seconds(5)) == std::future_status::ready) SDL_WaitThread(s_thread, nullptr), context_end();
	s_thread = nullptr;
}
}
