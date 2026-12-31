// OpenGL in the game's window, for the renderer's thread: Windows' own (SDL makes one only for a window that was made for
// it, and then its flat picture couldn't take over any more), SDL's everywhere else, Apple's Metal on an iPhone.
#include "gfx.h"
#include <SDL.h>
#ifdef _WIN32
#include "win.h"
#include <SDL_syswm.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if defined(__APPLE__) && (TARGET_OS_IPHONE || defined(HD2D_METAL)) // (HD2D_METAL: a Mac the same way, to test it)
#include "apple/MetalGl.h"
#include <SDL_metal.h>
#define HD_METAL
#endif
namespace hd {

static std::string s_have = "no OpenGL"; // what this computer offers, if that isn't enough
const std::string& context_offer() { return s_have; }

#ifdef _WIN32
static HWND s_hwnd;
static HDC s_dc;
static HGLRC s_ctx;
static BOOL(WINAPI* s_interval)(int);
void* context_window() { return s_hwnd; }
uint32_t context_flags() { return 0; }
bool context_prepare()
{
	SDL_SysWMinfo info;
	SDL_VERSION(&info.version);
	if (!SDL_GetWindowWMInfo(g_window, &info)) return false;
	s_hwnd = info.info.win.window;
	return true;
}
static void* find(const char* name)
{
	void* p = (void*)wglGetProcAddress(name);
	static const HMODULE gl = GetModuleHandleA("opengl32.dll");
	return p && (size_t)p > 3 && p != (void*)-1 ? p : (void*)GetProcAddress(gl, name); // (it finds none of OpenGL 1.1's)
}
bool context_create()
{
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); // the window's real pixels
	PIXELFORMATDESCRIPTOR pfd = { sizeof pfd, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 32 };
	auto format = [&](HDC dc) { if (!SetPixelFormat(dc, ChoosePixelFormat(dc, &pfd), &pfd)) logf("SetPixelFormat failed (%lu)", GetLastError()); };
	// First on a window of our own: if it doesn't work, SDL draws in the game's, and that has to be as it was.
	HWND trial = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
	HDC dc = GetDC(trial);
	format(dc);
	HGLRC tmp = wglCreateContext(dc);
	wglMakeCurrent(dc, tmp);
	auto told = [](GLenum what) {
		auto get = (const GLubyte*(WINAPI*)(GLenum))find("glGetString");
		const char* s = get ? (const char*)get(what) : nullptr;
		return std::string(s ? s : "none");
	};
	s_have = told(GL_VERSION) + " (" + told(GL_RENDERER) + ")";
	const auto make = (HGLRC(WINAPI*)(HDC, HGLRC, const int*))wglGetProcAddress("wglCreateContextAttribsARB");
	int attr[] = { 0x2091, 4, 0x2092, 1, 0x9126, 1, 0 }; // major and minor version, the core profile
#ifdef HD2D_TEST
	if (g_test && getenv("HD2D_ES")) attr[1] = 3, attr[3] = 2, attr[5] = 4; // (OpenGL ES 3.2, as phones have it)
#endif
	auto create = [&](HDC on) { return make && !(g_test && getenv("HD2D_OLDGL")) ? make(on, nullptr, attr) : nullptr; };
	s_ctx = create(dc);
	wglMakeCurrent(nullptr, nullptr);
	wglDeleteContext(tmp);
	if (s_ctx) {
		wglDeleteContext(s_ctx);
		s_dc = GetDC(s_hwnd);
		format(s_dc), s_ctx = create(s_dc);
	}
	ReleaseDC(trial, dc), DestroyWindow(trial);
	if (!s_ctx) return false;
	wglMakeCurrent(s_dc, s_ctx);
	s_interval = (BOOL(WINAPI*)(int))wglGetProcAddress("wglSwapIntervalEXT");
	return gl_init(find);
}
void context_drop() { wglMakeCurrent(nullptr, nullptr), wglDeleteContext(s_ctx); }
void context_end() {}
void context_swap() { SwapBuffers(s_dc); }
void context_vsync(int on) { if (s_interval) s_interval(on); }
void context_size(int& w, int& h) { RECT r = {}; GetClientRect(s_hwnd, &r), w = r.right, h = r.bottom; }
bool context_shown() { return !IsIconic(s_hwnd); }
void context_mouse(int& x, int& y) { POINT p; if (GetCursorPos(&p) && ScreenToClient(s_hwnd, &p)) x = p.x, y = p.y; }
void context_pause(bool) {}

#else
void* context_window() { return g_window; }
void context_mouse(int&, int&) {}
bool context_shown() { return !(SDL_GetWindowFlags(g_window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) || g_test; }

#ifdef HD_METAL
static SDL_MetalView s_view;
uint32_t context_flags() { return SDL_WINDOW_METAL; }
bool context_prepare() { return (s_view || (s_view = SDL_Metal_CreateView(g_window))) && metal_start(SDL_Metal_GetLayer(s_view)); } // (the view and its layer: only on this thread)
bool context_create() { return gl_init(metal_function); }
void context_drop() {}
void context_end() { SDL_Metal_DestroyView(s_view), s_view = nullptr; }
void context_swap() { metal_present(); }
void context_vsync(int) {}
void context_size(int& w, int& h) { SDL_Metal_GetDrawableSize(g_window, &w, &h); }
void context_pause(bool) { glFinish(); }
#else

static SDL_GLContext s_ctx;
uint32_t context_flags() // of the window that is to be made
{
#ifdef __ANDROID__
	constexpr bool es = true;
#else
	const bool es = getenv("HD2D_ES") != nullptr; // (a computer that has only that; tests)
#endif
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, es ? 3 : 4), SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 2 : 1);
	for (SDL_GLattr c : { SDL_GL_RED_SIZE, SDL_GL_GREEN_SIZE, SDL_GL_BLUE_SIZE }) SDL_GL_SetAttribute(c, 8);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0), SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_SetHint("SDL_MAC_OPENGL_ASYNC_DISPATCH", "1"); // (the name is in SDL since 2.24; or macOS waits for the game's thread while that waits for ours)
	return SDL_WINDOW_OPENGL;
}
bool context_prepare() // (macOS makes one only on the game's thread)
{
	if (!(s_ctx = SDL_GL_CreateContext(g_window))) { s_have = SDL_GetError(); return false; }
	SDL_GL_MakeCurrent(g_window, nullptr);
	return true;
}
bool context_create()
{
	if (SDL_GL_MakeCurrent(g_window, s_ctx)) { s_have = SDL_GetError(); return false; }
	if (gl_init(SDL_GL_GetProcAddress)) return true;
	const char *v = glGetString ? (const char*)glGetString(GL_VERSION) : nullptr, *card = v ? (const char*)glGetString(GL_RENDERER) : nullptr;
	if (v && card) s_have = std::string(v) + " (" + card + ")";
	SDL_GL_MakeCurrent(g_window, nullptr);
	return false;
}
void context_drop() { SDL_GL_MakeCurrent(g_window, nullptr); }
void context_end() { SDL_GL_DeleteContext(s_ctx), s_ctx = nullptr; }
void context_swap() { SDL_GL_SwapWindow(g_window); }
void context_vsync(int on) { SDL_GL_SetSwapInterval(on); }
void context_size(int& w, int& h) { SDL_GL_GetDrawableSize(g_window, &w, &h); }
void context_pause(bool away) // a phone's window goes and comes back as another one
{
	if (away) glFinish(), SDL_GL_MakeCurrent(g_window, nullptr);
	else for (int i = 0; SDL_GL_MakeCurrent(g_window, s_ctx) && i < 100; i++) SDL_Delay(50);
}
#endif
#endif
}
