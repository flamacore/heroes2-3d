// The engine's side of the renderer: its window, its picture, its events (src/engine/hd2d_api.h). All of it is called by the game's thread.
#include "gfx.h"
#include "hd2d_api.h"
#include "host.h"
#include "system.h"
#include <SDL.h>
#include <SDL_syswm.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <mutex>
namespace hd {

std::string g_dir, g_own;
bool g_test;
HWND g_hwnd;
int g_game_w = 640, g_game_h = 480;
float g_mouse_u = .5f, g_mouse_v = .5f;
Host g_host;

void logf(const char* fmt, ...)
{
	static std::mutex mx;
	std::lock_guard<std::mutex> l(mx);
	static FILE* f = fopen((g_own + "heroes2-3d.log").c_str(), "w");
	if (!f) return;
	SYSTEMTIME t;
	GetLocalTime(&t);
	fprintf(f, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
	va_list a;
	va_start(a, fmt), vfprintf(f, fmt, a), va_end(a);
	fputc('\n', f), fflush(f);
}

RECT picture_in(int w, int h) // the game's picture in a window: all of it, or as much as keeps its proportions
{
	const double a = (double)g_game_w / g_game_h, b = (double)w / h;
	const int pw = b > a * 1.01 ? (int)lround(h * a) : w, ph = b < a / 1.01 ? (int)lround(w / a) : h;
	const int x = (w - pw) / 2, y = (h - ph) / 2;
	return { x, y, x + pw, y + ph };
}

static SDL_Window* s_window;
static void screenshot()
{
	const std::string dir = g_own + "screenshots";
	if (!CreateDirectoryA(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) { logf("Cannot create %s", dir.c_str()); return; }
	static int next; // (the last one may still wait to be written: its number is taken)
	while (next < 10000) {
		char name[32];
		sprintf_s(name, "\\3d%04d.png", next++);
		const std::string path = dir + name;
		if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND) { gfx_dump(path.c_str(), 0, false); return; }
	}
}
static POINT s_at; // the mouse in the game's picture
static POINT to_game(int x, int y) // from the window's pixels
{
	int w = 0, h = 0;
	SDL_GetWindowSize(s_window, &w, &h);
	if (w < 1 || h < 1) return { x, y };
	const RECT q = picture_in(w, h);
	auto to = [](int v, int a, int b, int n) { return (LONG)std::clamp((int)floor((v - a + .5) * n / std::max(b - a, 1)), 0, n - 1); };
	return { to(x, q.left, q.right, g_game_w), to(y, q.top, q.bottom, g_game_h) };
}
static void (*s_pointer)();
static bool on_event(SDL_Event& e)
{
	static bool arrow; // (the settings' closing button is pressed on the renderer's thread)
	if (arrow != g_menu) { arrow = g_menu; if (s_pointer) s_pointer(); }
#ifdef HD2D_TEST
	if (g_test && test_event(e)) return true;
#endif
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
		const POINT p = to_game(*mx, *my);
		if (g_menu) return menu_event(e, p.x * g_out_w / g_game_w, p.y * g_out_h / g_game_h);
		s_at = p, *mx = p.x, *my = p.y;
		g_mouse_u = (float)p.x / g_game_w, g_mouse_v = (float)p.y / g_game_h;
	} else if (g_menu && menu_event(e, 0, 0)) return true;
	if (e.type >= SDL_MOUSEMOTION && e.type <= SDL_MOUSEWHEEL) {
		if (battle_drag(e, s_at.x, s_at.y) || (g_host.mouse && g_host.mouse(e, s_at.x, s_at.y))) return true;
		if (e.type == SDL_MOUSEWHEEL && e.wheel.y && g_map_shown && picture_is_map((s_at.x + .5f) / g_game_w, (s_at.y + .5f) / g_game_h)) { // over the map: zoom
			cfg.zoom = std::clamp(cfg.zoom * powf(1.12f, (float)e.wheel.y), .6f, 3.f);
			return true;
		}
	}
	return false;
}
static void init()
{
	char exe[MAX_PATH] = "";
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	g_dir = exe, g_dir.resize(g_dir.find_last_of('\\') + 1);
	g_own = System::GetConfigDirectory("fheroes2");
	if (!g_own.empty() && g_own.back() != '\\' && g_own.back() != '/') g_own += '\\';
	config_load();
#ifdef HD2D_TEST
	if (getenv("HD2D_TEST")) g_test = true, test_init();
#endif
}
}

// On a laptop with two graphics cards: the fast one, please.
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace hd2d {
using namespace hd;

static bool s_active, s_refused;
bool isActive() { return s_active; }
bool attach(SDL_Window* window, const int32_t gameWidth, const int32_t gameHeight)
{
	if (s_refused) return false;
	g_game_w = gameWidth, g_game_h = gameHeight;
	if (s_active) return true;
	init();
	SDL_SysWMinfo info;
	SDL_VERSION(&info.version);
	if (!SDL_GetWindowWMInfo(window, &info)) { s_refused = true; return false; }
	g_hwnd = info.info.win.window, s_window = window;
	s_active = gfx_start(), s_refused = !s_active;
	return s_active;
}
void detach()
{
	if (s_active) gfx_stop();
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
