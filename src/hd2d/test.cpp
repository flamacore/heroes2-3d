// The test driver (HD2D_TEST=name, only in builds with /p:HD2DTest=1): the game runs on a desktop of its own, which nobody sees
// (tools/hd2d/h2.py); no sound, the mouse left alone. It takes commands on the pipe \\.\pipe\h2hd_<name>: one line each, one line back.
#ifdef HD2D_TEST
#include "gfx.h"
#include "host.h"
#include <SDL.h>
#ifdef _WIN32
#include "win.h"
#include <dbghelp.h>
#include <psapi.h>
#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "psapi.lib")
#else
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif
#include <algorithm>
#include <cmath>
#include <future>
#include <mutex>
namespace hd {

struct Point { int x, y; };
static Point s_mouse = { 5, 5 }; // in the game's pixels
static Point window_mouse()
{
	int w, h;
	SDL_GetWindowSize(g_window, &w, &h);
	const Box r = picture_in(w, h);
	return { r.left + (s_mouse.x * 2 + 1) * (r.right - r.left) / (g_game_w * 2), r.top + (s_mouse.y * 2 + 1) * (r.bottom - r.top) / (g_game_h * 2) };
}
static uint32_t s_held; // the buttons
static void motion() { const Point p = window_mouse(); SDL_Event e = {}; e.type = SDL_MOUSEMOTION, e.motion.state = s_held, e.motion.x = p.x, e.motion.y = p.y; SDL_PushEvent(&e); }
static void button(int b, bool down) { s_held = down ? s_held | SDL_BUTTON(b) : s_held & ~SDL_BUTTON(b); const Point p = window_mouse(); SDL_Event e = {}; e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP, e.button.button = (uint8_t)b, e.button.state = down, e.button.clicks = 1, e.button.x = p.x, e.button.y = p.y; SDL_PushEvent(&e); }
static void key(SDL_Keycode k, int mod, bool down) { SDL_Event e = {}; e.type = down ? SDL_KEYDOWN : SDL_KEYUP, e.key.state = down, e.key.keysym.sym = k, e.key.keysym.mod = (uint16_t)mod; SDL_PushEvent(&e); }

struct Ask { std::string line; std::promise<std::string> answer; };
bool test_event(const SDL_Event& e) // (the game's thread)
{
	if (e.type != SDL_USEREVENT || !e.user.data1) return false;
	auto* a = (Ask*)e.user.data1;
	a->answer.set_value(test_game(a->line));
	return true;
}
static std::string on_game(const std::string& line)
{
	auto* a = new Ask{ line }; // (left behind when the game doesn't answer in time)
	auto f = a->answer.get_future();
	SDL_Event e = {};
	e.type = SDL_USEREVENT, e.user.data1 = a;
	SDL_PushEvent(&e);
	return f.wait_for(std::chrono::seconds(20)) == std::future_status::ready ? f.get() : "the game doesn't answer";
}

static FILE* s_raw;
static std::string command(const char* line)
{
	char op[32] = "", a[512] = "", b[512] = "", c[512] = "", out[512];
	sscanf(line, "%31s %511s %511s %511s", op, a, b, c);
	const std::string o = op;
	if (o == "move" || o == "click" || o == "rclick" || o == "down" || o == "up" || o == "rdown" || o == "rup") {
		const int n = o[0] == 'r' ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
		if (*a) s_mouse = { atoi(a), atoi(b) };
		motion();
		if (o == "move") return "ok";
		SDL_Delay(60);
		if (o != "up" && o != "rup") button(n, true);
		if (o == "down" || o == "rdown") return "ok";
		SDL_Delay(80);
		button(n, false);
		return "ok";
	}
	if (o == "mdrag") { // from the mouse's place by a, b with the middle button
		button(SDL_BUTTON_MIDDLE, true), SDL_Delay(80);
		for (int i = 1, x = s_mouse.x, y = s_mouse.y; i <= 10; i++, SDL_Delay(30)) s_mouse = { x + atoi(a) * i / 10, y + atoi(b) * i / 10 }, motion();
		button(SDL_BUTTON_MIDDLE, false);
		return "ok";
	}
	if (o == "key") { // key NAME [ctrl][shift][alt] [ms]
		SDL_Keycode k = SDL_GetKeyFromName(a);
		if (k == SDLK_UNKNOWN) return "no such key";
		const int mod = (strstr(b, "ctrl") ? KMOD_LCTRL : 0) | (strstr(b, "shift") ? KMOD_LSHIFT : 0) | (strstr(b, "alt") ? KMOD_LALT : 0);
		key(k, mod, true), SDL_Delay(*c ? atoi(c) : 60), key(k, mod, false);
		return "ok";
	}
	if (o == "finger") { // finger 1|2 down|up|to X Y, in the game's pixels
		int id = 0, x = 0, y = 0;
		char what[8] = "";
		sscanf(line, "%*s %d %7s %d %d", &id, what, &x, &y);
		SDL_Event e = {};
		e.type = *what == 'd' ? SDL_FINGERDOWN : *what == 'u' ? SDL_FINGERUP : SDL_FINGERMOTION, e.tfinger.touchId = 77, e.tfinger.fingerId = id;
		int w, h;
		SDL_GetWindowSize(g_window, &w, &h);
		const Box r = picture_in(w, h);
		e.tfinger.x = (r.left + (x + .5f) * (r.right - r.left) / g_game_w) / w, e.tfinger.y = (r.top + (y + .5f) * (r.bottom - r.top) / g_game_h) / h, e.tfinger.pressure = 1;
		SDL_PushEvent(&e);
		return "ok";
	}
	if (o == "wheel") { SDL_Event e = {}; e.type = SDL_MOUSEWHEEL, e.wheel.y = atoi(a); SDL_PushEvent(&e); return "ok"; }
	if (o == "shot") { // the game's own picture, raw
		if (!(s_raw = fopen(a, "wb"))) return "no file";
		uint32_t no = ~0u;
		int w = 0, h = 0;
		bool map;
		const bool ok = scene_picture(no, w, h, map, [](const uint32_t* px, int w, int h) { const int32_t d[2] = { w, h }; fwrite(d, 4, 2, s_raw), fwrite(px, 4, (size_t)w * h, s_raw); });
		fclose(s_raw);
		return ok ? "ok" : "no picture";
	}
	if (o == "hd") { gfx_dump(a, atoi(b)); return hd_stats(); } // what the player sees: hd file [1: and the layers under it]
	if (o == "set") { if (!config_set(a, (float)atof(b))) return "no such setting"; if (!strcmp(a, "on") && g_host.redraw) return on_game("redraw"); return "ok"; }
	if (o == "defaults") { cfg = Config(); return "ok"; }
	if (o == "preset") { config_preset(atoi(a)); return "ok"; }
	if (o == "bare") { g_bare = atoi(a); return "ok"; }
	if (o == "rec") { gfx_record(a, atoi(b), (float)atof(c)); return "ok"; }
	if (o == "recording") return std::to_string(gfx_recording());
	if (o == "clock") return std::to_string(test_skip(atof(a)));
	if (o == "menu") { menu_open(!g_menu); return "ok"; }
	if (o == "stats") return hd_stats();
	if (o == "check") return land_check() && camera_check() && town_check() ? "ok" : "FAILED";
	if (o == "win") {
		int x, y, w, h;
		SDL_GetWindowPosition(g_window, &x, &y), SDL_GetWindowSize(g_window, &w, &h);
		snprintf(out, sizeof out, "%d,%d to %d,%d client %dx%d picture %d,%d %dx%d game %dx%d", x, y, x + w, y + h, w, h, g_out_x, g_out_y, g_out_w, g_out_h, g_game_w, g_game_h);
		return out;
	}
	if (o == "size") { SDL_SetWindowSize(g_window, atoi(a), atoi(b)); return "ok"; }
	if (o == "pause") { gfx_pause(atoi(a)); return "ok"; } // (as when a phone shows another program)
#ifdef _WIN32
	if (o == "mem") {
		PROCESS_MEMORY_COUNTERS_EX m = { sizeof m };
		GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&m, sizeof m);
		snprintf(out, sizeof out, "%zu MB in use, %zu MB its own", m.WorkingSetSize >> 20, m.PrivateUsage >> 20);
		return out;
	}
#endif
	if (o == "spot") { // where a tile is on the screen, in the game's pixels, and which tile the mouse would mean there
		const auto w = scene_latest();
		if (!w || w->battle || w->town) return "no map";
		const Camera cam = hd_camera();
		const float x = atoi(a) * 32 + 16.f, y = atoi(b) * 32 + 16.f;
		float u, v, far_, hx = x, hy = y;
		if (!camera_project(cam, x, y, land_height(w->map->land[w->z], x, y), u, v, far_)) return "behind the camera";
		const Spr* s = scene_hit(*w, cam, u, v, hx, hy);
		snprintf(out, sizeof out, "%d %d %d %d %d", (int)(w->rx + u * w->rw), (int)(w->ry + v * w->rh), s != nullptr, (int)floorf(hx / 32), (int)floorf(hy / 32));
		return out;
	}
	if (o == "state") { const auto w = scene_latest(); snprintf(out, sizeof out, "%s menu %d", g_battle_shown ? "battle" : g_town_shown ? "town" : g_map_shown ? "map" : "flat", g_menu); return out; }
	if (o == "quit") { logf("test: quit"); _Exit(0); }
	return on_game(line);
}
#ifdef _WIN32
static DWORD WINAPI pipe_thread(void*)
{
	const std::string name = std::string("\\\\.\\pipe\\h2hd_") + getenv("HD2D_TEST");
	for (;;) {
		HANDLE p = CreateNamedPipeA(name.c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_WAIT, 1, 65536, 65536, 0, nullptr);
		if (p == INVALID_HANDLE_VALUE) { logf("test: no pipe (%lu)", GetLastError()); return 0; }
		if (!ConnectNamedPipe(p, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) { CloseHandle(p); continue; }
		std::string line;
		char ch;
		DWORD n;
		while (ReadFile(p, &ch, 1, &n, nullptr) && n) {
			if (ch != '\n') { if (ch != '\r') line += ch; continue; }
			std::string r = command(line.c_str()) + "\n";
			line.clear();
			if (!WriteFile(p, r.data(), (DWORD)r.size(), &n, nullptr)) break;
		}
		DisconnectNamedPipe(p), CloseHandle(p);
	}
}
static DWORD WINAPI quiet_thread(void*) // a test must not be heard: whatever opens the sound card ends it
{
	for (;; Sleep(20)) if (GetModuleHandleA("AudioSes.dll") || GetModuleHandleA("wdmaud.drv")) { logf("test: sound! ending it"); TerminateProcess(GetCurrentProcess(), 99); }
}
static LONG WINAPI crashed(EXCEPTION_POINTERS* x)
{
	static LONG once;
	if (InterlockedIncrement(&once) > 1) return EXCEPTION_EXECUTE_HANDLER;
	logf("CRASH %08lx at %p", x->ExceptionRecord->ExceptionCode, x->ExceptionRecord->ExceptionAddress);
	HANDLE me = GetCurrentProcess();
	SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME), SymInitialize(me, nullptr, TRUE);
	CONTEXT c = *x->ContextRecord;
	STACKFRAME64 f = {};
#ifdef _WIN64
	constexpr DWORD machine = IMAGE_FILE_MACHINE_AMD64;
	f.AddrPC.Offset = c.Rip, f.AddrFrame.Offset = c.Rbp, f.AddrStack.Offset = c.Rsp;
#else
	constexpr DWORD machine = IMAGE_FILE_MACHINE_I386;
	f.AddrPC.Offset = c.Eip, f.AddrFrame.Offset = c.Ebp, f.AddrStack.Offset = c.Esp;
#endif
	f.AddrPC.Mode = f.AddrFrame.Mode = f.AddrStack.Mode = AddrModeFlat;
	for (int i = 0; i < 30 && StackWalk64(machine, me, GetCurrentThread(), &f, &c, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr) && f.AddrPC.Offset; i++) {
		char buf[sizeof(SYMBOL_INFO) + 256] = {};
		auto* s = (SYMBOL_INFO*)buf;
		s->SizeOfStruct = sizeof *s, s->MaxNameLen = 255;
		DWORD64 off = 0;
		DWORD col = 0;
		IMAGEHLP_LINE64 l = { sizeof l };
		SymFromAddr(me, f.AddrPC.Offset, &off, s);
		if (SymGetLineFromAddr64(me, f.AddrPC.Offset, &col, &l)) logf("  %s %s:%lu", s->Name, strrchr(l.FileName, '\\') ? strrchr(l.FileName, '\\') + 1 : l.FileName, l.LineNumber);
		else logf("  %s +%llx", s->Name, off);
	}
	return EXCEPTION_EXECUTE_HANDLER;
}
void test_init()
{
	SetUnhandledExceptionFilter(crashed);
	SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
	CloseHandle(CreateThread(nullptr, 0, quiet_thread, nullptr, 0, nullptr));
	CloseHandle(CreateThread(nullptr, 0, pipe_thread, nullptr, 0, nullptr));
	logf("test: %s", getenv("HD2D_TEST"));
}
#else // the same on a socket: a path in /tmp
static int pipe_thread(void*)
{
	sockaddr_un at = {};
	at.sun_family = AF_UNIX;
	snprintf(at.sun_path, sizeof at.sun_path, "/tmp/h2hd_%s", getenv("HD2D_TEST"));
	unlink(at.sun_path);
	const int s = socket(AF_UNIX, SOCK_STREAM, 0);
	if (bind(s, (sockaddr*)&at, sizeof at) || listen(s, 1)) { logf("test: no socket"); return 0; }
	for (;;) {
		const int p = accept(s, nullptr, nullptr);
		std::string line;
		for (char ch; read(p, &ch, 1) == 1;) {
			if (ch != '\n') { line += ch; continue; }
			const std::string r = command(line.c_str()) + "\n";
			line.clear();
			if (write(p, r.data(), r.size()) < 0) break;
		}
		close(p);
	}
}
void test_init()
{
	SDL_DetachThread(SDL_CreateThread(pipe_thread, "test", nullptr));
	logf("test: %s", getenv("HD2D_TEST"));
}
#endif
}
#endif
