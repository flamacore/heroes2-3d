// The engine's side of the renderer: its window, its picture, its events (src/engine/hd2d_api.h). All of it is called by the game's thread.
#include "gfx.h"
#include "hd2d_api.h"
#include "host.h"
#include "system.h"
#include <SDL.h>
#ifdef _WIN32
#include "win.h"
#endif
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <ctime>
#include <filesystem>
#include <mutex>
namespace hd {

std::string g_dir, g_own;
bool g_test;
SDL_Window* g_window;
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
const bool g_mobile = true;
#elif defined(HD2D_TEST)
const bool g_mobile = getenv("HD2D_MOBILE") != nullptr;
#else
const bool g_mobile = false;
#endif
int g_game_w = 640, g_game_h = 480;
float g_mouse_u = .5f, g_mouse_v = .5f;
Host g_host;

void logf(const char* fmt, ...)
{
	static std::mutex mx;
	std::lock_guard<std::mutex> l(mx);
	static FILE* f = fopen((g_own + "heroes2-3d.log").c_str(), "w");
	if (!f) return;
	const auto now = std::chrono::system_clock::now();
	const time_t t = std::chrono::system_clock::to_time_t(now);
	char at[16] = "";
	strftime(at, sizeof at, "%H:%M:%S", localtime(&t));
	fprintf(f, "%s.%03d ", at, (int)(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000));
	va_list a;
	va_start(a, fmt), vfprintf(f, fmt, a), va_end(a);
	fputc('\n', f), fflush(f);
}

Box picture_in(int w, int h) // the game's picture in a window: all of it, or as much as keeps its proportions
{
	const double a = (double)g_game_w / g_game_h, b = (double)w / h;
	const int pw = b > a * 1.01 ? (int)lround(h * a) : w, ph = b < a / 1.01 ? (int)lround(w / a) : h;
	const int x = (w - pw) / 2, y = (h - ph) / 2;
	return { x, y, x + pw, y + ph };
}

static void screenshot()
{
	const std::string dir = System::concatPath(g_own, "screenshots");
	if (!System::IsDirectory(dir) && !System::MakeDirectory(dir)) { logf("Cannot create %s", dir.c_str()); return; }
	static int next; // (the last one may still wait to be written: its number is taken)
	while (next < 10000) {
		char name[32];
		snprintf(name, sizeof name, "3d%04d.png", next++);
		const std::string path = System::concatPath(dir, name);
		if (!System::IsFile(path)) { gfx_dump(path.c_str(), 0, false); return; }
	}
}
struct Point { int x, y; };
static Point s_at; // the mouse in the game's picture
static Point to_game(int x, int y) // from the window's pixels
{
	int w = 0, h = 0;
	SDL_GetWindowSize(g_window, &w, &h);
	if (w < 1 || h < 1) return { x, y };
	const Box q = picture_in(w, h);
	auto to = [](int v, int a, int b, int n) { return std::clamp((int)floor((v - a + .5) * n / std::max(b - a, 1)), 0, n - 1); };
	return { to(x, q.left, q.right, g_game_w), to(y, q.top, q.bottom, g_game_h) };
}
static void (*s_pointer)();
// Fingers. One is the left mouse button and a second one the right, says the game. We are in between: two that move turn and zoom the
// camera, so the game learns of the second one only when it has kept still for a moment (or was only a tap).
static bool zoom_map(float by)
{
	if (!g_map_shown || !picture_is_map((s_at.x + .5f) / g_game_w, (s_at.y + .5f) / g_game_h)) return false;
	cfg.zoom = std::clamp(cfg.zoom * by, .6f, 3.f);
	return true;
}
static bool on_finger(SDL_Event& e)
{
	static constexpr float OURS = -7; // (the pressure of those that we send to ourselves)
	struct Finger { SDL_FingerID id; float x, y; };
	static Finger f[2];
	static int down;
	static enum { NONE, WAITS, GAMES, CAMERA } two; // the second one: not known yet what for, the game's right button, the camera
	static SDL_Event held; // its arrival
	static float far_, mx, my;
	if (e.type < SDL_FINGERDOWN || e.type > SDL_FINGERMOTION || SDL_GetTouchDeviceType(e.tfinger.touchId) == SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE) return false; // (a touchpad)
	auto& t = e.tfinger;
	int w = 1, h = 1;
	SDL_GetWindowSize(g_window, &w, &h);
	const bool ours = t.pressure == OURS;
	if (!ours) { // to a place in the game's picture
		const Point p = to_game((int)(t.x * w), (int)(t.y * h));
		if (g_menu) {
			static SDL_FingerID one;
			if (e.type == SDL_FINGERDOWN) one = t.fingerId;
			SDL_Event m = {};
			m.type = e.type == SDL_FINGERDOWN ? SDL_MOUSEBUTTONDOWN : e.type == SDL_FINGERUP ? SDL_MOUSEBUTTONUP : SDL_MOUSEMOTION, m.button.button = SDL_BUTTON_LEFT;
			if (t.fingerId == one) menu_event(m, p.x * g_out_w / g_game_w, p.y * g_out_h / g_game_h);
			if (e.type != SDL_FINGERUP) return true; // (the game may still wait for one to go)
		}
		t.x = (p.x + .5f) / g_game_w, t.y = (p.y + .5f) / g_game_h;
	}
	int i = 0;
	while (i < down && f[i].id != t.fingerId) i++;
	auto measure = [&] { far_ = hypotf((f[0].x - f[1].x) * g_game_w, (f[0].y - f[1].y) * g_game_h), mx = f[0].x + f[1].x, my = f[0].y + f[1].y; };
	auto send = [&](const SDL_Event& v) { SDL_Event c = v; c.tfinger.pressure = OURS, SDL_PushEvent(&c); };
	switch (e.type) {
	case SDL_FINGERDOWN:
		if (ours) return two != WAITS || (two = GAMES, false); // it kept still
		if (down > 1 || (down && f[0].id == t.fingerId)) return true;
		f[down++] = { t.fingerId, t.x, t.y };
		if (down == 1) { two = NONE, s_at = { (int)(t.x * g_game_w), (int)(t.y * g_game_h) }, g_mouse_u = t.x, g_mouse_v = t.y; return false; }
		if (!g_battle_shown && !g_map_shown) { two = GAMES; return false; }
		two = WAITS, held = e, measure();
		SDL_AddTimer(130, [](Uint32, void* p) -> Uint32 { SDL_Event c = *(SDL_Event*)p; c.tfinger.pressure = OURS, SDL_PushEvent(&c); return 0; }, &held);
		return true;
	case SDL_FINGERMOTION: {
		if (i >= down) return !ours;
		f[i].x = t.x, f[i].y = t.y;
		if (two != WAITS && two != CAMERA) { if (!i) g_mouse_u = t.x, g_mouse_v = t.y; return false; }
		const float was = far_, dx = (f[0].x + f[1].x - mx) / 2 * g_game_w, dy = (f[0].y + f[1].y - my) / 2 * g_game_h;
		const float now_ = hypotf((f[0].x - f[1].x) * g_game_w, (f[0].y - f[1].y) * g_game_h);
		if (two == WAITS) {
			if (fabsf(now_ - was) + fabsf(dx) + fabsf(dy) < g_game_h * .03f) return true;
			two = CAMERA, send(held); // (it comes and goes at once: so the first finger is no click any more)
			SDL_Event up = held;
			up.type = SDL_FINGERUP, send(up);
		}
		measure();
		if (was > 1 && now_ > 1) { if (g_battle_shown) battle_turn(dx, dy, now_ / was); else zoom_map(now_ / was); }
		return true;
	}
	default:
		if (ours) return false;
		if (i >= down) return true;
		if (i == 0 && down == 2) f[0] = f[1];
		down--;
		if (two == WAITS) { // a tap of two
			two = GAMES;
			send(held), send(e);
			return true;
		}
		return two == CAMERA && i == 1;
	}
}
static bool on_event(SDL_Event& e)
{
	static bool arrow; // (the settings' closing button is pressed on the renderer's thread)
	if (arrow != g_menu) { arrow = g_menu; if (s_pointer) s_pointer(); }
#ifdef HD2D_TEST
	if (g_test && test_event(e)) return true;
#endif
	if (e.type >= SDL_FINGERDOWN && e.type <= SDL_FINGERMOTION) return on_finger(e);
	int *mx = nullptr, *my = nullptr;
	switch (e.type) {
	case SDL_WINDOWEVENT:
		if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) gfx_active(false);
		if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) gfx_active(true);
		return false;
	case SDL_MOUSEMOTION: mx = &e.motion.x, my = &e.motion.y; break;
	case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: mx = &e.button.x, my = &e.button.y; break;
	case SDL_KEYDOWN: {
		const auto& k = e.key.keysym;
		const bool ctrl = k.mod & KMOD_CTRL, shift = k.mod & KMOD_SHIFT;
		if (ctrl && k.sym == SDLK_o) {
			if (e.key.repeat) return true;
			if (shift) { cfg.on = !cfg.on, config_save(); if (g_host.redraw) g_host.redraw(); }
			else menu_open(!g_menu);
			return true;
		}
		if (ctrl && shift && k.sym == SDLK_f) { if (!e.key.repeat) cfg.fog_smoke = (cfg.fog_smoke + 1) % 3, config_save(); return true; }
		if (ctrl && shift && k.sym == SDLK_r) { if (!e.key.repeat && g_host.reveal) g_host.reveal(); return true; }
		if (k.sym == SDLK_F11 && !g_menu) { if (!e.key.repeat) screenshot(); return true; }
		break;
	}
	}
	if (mx) {
		const Point p = to_game(*mx, *my);
		if (g_menu) return menu_event(e, p.x * g_out_w / g_game_w, p.y * g_out_h / g_game_h);
		s_at = p, *mx = p.x, *my = p.y;
		g_mouse_u = (float)p.x / g_game_w, g_mouse_v = (float)p.y / g_game_h;
	} else if (g_menu && menu_event(e, 0, 0)) return true;
	if (e.type >= SDL_MOUSEMOTION && e.type <= SDL_MOUSEWHEEL) {
		if (battle_drag(e, s_at.x, s_at.y) || (g_host.mouse && g_host.mouse(e, s_at.x, s_at.y))) return true;
		if (e.type == SDL_MOUSEWHEEL && e.wheel.y && zoom_map(powf(1.12f, (float)e.wheel.y))) return true;
	}
	return false;
}
static void init()
{
#ifdef _WIN32
	char exe[MAX_PATH] = "";
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	g_dir = exe, g_dir.resize(g_dir.find_last_of('\\') + 1);
#endif
	g_own = System::GetConfigDirectory("fheroes2");
	if (!System::IsDirectory(g_own)) System::MakeDirectory(g_own);
	if (const char slash = (char)std::filesystem::path::preferred_separator; !g_own.empty() && g_own.back() != slash && g_own.back() != '/') g_own += slash;
	config_load();
#ifdef HD2D_TEST
	if (getenv("HD2D_TEST")) g_test = true, test_init();
#endif
}
}

#ifdef _WIN32 // on a laptop with two graphics cards: the fast one, please
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace hd2d {
using namespace hd;

static bool s_active, s_refused;
bool isActive() { return s_active; }
uint32_t windowFlags() { return s_refused ? 0 : context_flags(); }
static int SDLCALL on_away(void*, SDL_Event* e) // (at once, on whatever thread it is: afterwards a phone takes the window away)
{
	if (e->type == SDL_APP_WILLENTERBACKGROUND) gfx_pause(true);
	if (e->type == SDL_APP_DIDENTERFOREGROUND) gfx_pause(false);
	return 0;
}
bool attach(SDL_Window* window, const int32_t gameWidth, const int32_t gameHeight)
{
	if (s_refused) return false;
	g_game_w = gameWidth, g_game_h = gameHeight;
	if (s_active) return true;
	g_window = window;
	init();
	s_active = gfx_start(), s_refused = !s_active;
	if (s_active) SDL_AddEventWatch(on_away, nullptr);
	return s_active;
}
void detach()
{
	if (s_active) SDL_DelEventWatch(on_away, nullptr), gfx_stop();
	s_active = false, s_refused = true;
}
void show(const void* pixels, const int32_t width, const int32_t height, const int32_t pitch)
{
	if (!g_host.arrange) { record_picture((const uint32_t*)pixels, width, height, pitch); return; }
	static std::vector<uint32_t> p;
	p.resize((size_t)width * height);
	for (int y = 0; y < height; y++) memcpy(&p[(size_t)y * width], (const char*)pixels + (size_t)y * pitch, (size_t)width * 4);
	g_host.arrange(p, width, height);
	record_picture(p.data(), width, height, width * 4);
}
// How bright the key colours are; image.cpp's table for shadows goes by the same numbers
static const float BRIGHT[10] = { 0, 1, .88f, .77f, .66f, .55f, .44f, .32f, .2f, .1f };
void setKeyColors(std::vector<uint32_t>& palette)
{
	for (int i = keyColor; i <= keyColorLast && i < (int)palette.size(); i++) palette[i] = 0x10001u * (uint32_t)(BRIGHT[i] * 255 + .5f);
}
void dimKeyColors(std::vector<uint8_t>& palette, const uint8_t alpha)
{
	for (int i = keyColor; i <= keyColorLast; i++) {
		const float b = BRIGHT[i] * alpha / 255;
		int best = 0;
		for (int k = keyColor; k <= keyColorLast; k++) if (fabsf(BRIGHT[k] - b) < fabsf(BRIGHT[best] - b)) best = k;
		palette[i] = (uint8_t)best;
	}
}
bool handleEvent(SDL_Event& event) { return s_active && on_event(event); }
void openSettings() { menu_open(true); }
bool isSettingsOpen() { return g_menu; }
void setPointerUpdater(void (*updater)()) { s_pointer = updater; }
void setVSync(const bool enable) { cfg.vsync = enable; }
}
