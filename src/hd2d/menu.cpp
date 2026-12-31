// The settings menu (Ctrl+O): Dear ImGui over the finished picture, made from the table OPTS. The game's thread feeds it
// the window's messages, the renderer's draws it: one lock around both.
#include "gfx.h"
#include "rt.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "host.h"
#include <SDL.h>
#include <algorithm>
#include <mutex>
namespace hd {

bool g_menu;
static std::mutex s_mx;
static bool s_ready;
static ImFont* s_numbers;
static int s_text;
static float s_ui = 1;
static POINT s_mouse;

static ImGuiKey key_of(SDL_Keycode k)
{
	switch (k) {
	case SDLK_TAB: return ImGuiKey_Tab; case SDLK_LEFT: return ImGuiKey_LeftArrow; case SDLK_RIGHT: return ImGuiKey_RightArrow;
	case SDLK_UP: return ImGuiKey_UpArrow; case SDLK_DOWN: return ImGuiKey_DownArrow; case SDLK_RETURN: case SDLK_KP_ENTER: return ImGuiKey_Enter;
	case SDLK_BACKSPACE: return ImGuiKey_Backspace; case SDLK_DELETE: return ImGuiKey_Delete; case SDLK_HOME: return ImGuiKey_Home;
	case SDLK_END: return ImGuiKey_End; case SDLK_SPACE: return ImGuiKey_Space;
	}
	return ImGuiKey_None;
}

bool menu_event(const SDL_Event& e, int x, int y) // (the game's thread) x, y: the mouse in our picture; true: it was ours
{
	if (!g_menu) return false;
	std::lock_guard<std::mutex> k(s_mx);
	if (!s_ready) return e.type >= SDL_KEYDOWN && e.type <= SDL_MOUSEWHEEL;
	ImGuiIO& io = ImGui::GetIO();
	switch (e.type) {
	case SDL_MOUSEMOTION: s_mouse = { x, y }; return true;
	case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP:
		s_mouse = { x, y };
		if (e.button.button == SDL_BUTTON_LEFT) io.AddMousePosEvent((float)x, (float)y), io.AddMouseButtonEvent(0, e.type == SDL_MOUSEBUTTONDOWN);
		return true;
	case SDL_MOUSEWHEEL: io.AddMouseWheelEvent(0, (float)e.wheel.y); return true;
	case SDL_KEYDOWN: case SDL_KEYUP: {
		const bool down = e.type == SDL_KEYDOWN;
		const SDL_Keycode c = e.key.keysym.sym;
		if (down && c == SDLK_ESCAPE) { menu_open(false); return true; }
		if (c == SDLK_LCTRL || c == SDLK_RCTRL) io.AddKeyEvent(ImGuiMod_Ctrl, down);
		if (ImGuiKey i = key_of(c)) io.AddKeyEvent(i, down);
		// (the game never asks SDL for texts: numbers are all that is typed here)
		if (down && c >= SDLK_0 && c <= SDLK_9) io.AddInputCharacter((unsigned)c);
		if (down && c >= SDLK_KP_1 && c <= SDLK_KP_9) io.AddInputCharacter('1' + (unsigned)(c - SDLK_KP_1));
		if (down && (c == SDLK_KP_0 || c == SDLK_PERIOD || c == SDLK_KP_PERIOD || c == SDLK_MINUS)) io.AddInputCharacter(c == SDLK_KP_0 ? '0' : c == SDLK_MINUS ? '-' : '.');
		return true;
	}
	}
	return false;
}

void menu_open(bool on)
{
	if (g_menu && !on) config_save();
	g_menu = on;
}

static void fonts(float scale)
{
	ImGuiIO& io = ImGui::GetIO();
	if (s_ready) {
		ImGui_ImplOpenGL3_DestroyFontsTexture();
		io.Fonts->Clear();
	}
	s_ui = scale;
	s_text = cfg.clear_text;
	char windows[MAX_PATH];
	GetWindowsDirectoryA(windows, MAX_PATH);
	const std::string dir = std::string(windows) + "\\Fonts\\";
	ImFontConfig fc;
	if (s_text) fc.OversampleV = 2, fc.RasterizerMultiply = 1.07f;
	auto load = [&](const char* name, float pixels, const ImWchar* range = nullptr) -> ImFont* {
		const std::string path = dir + name;
		if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES) return nullptr;
		return io.Fonts->AddFontFromFileTTF(path.c_str(), roundf(pixels * s_ui), &fc, range);
	};
	static const ImWchar latin[] = { 32, 0x17f, 0 };
	if (!load("segoeui.ttf", s_text ? 19.f : 18.f, latin)) {
		fc.SizePixels = 13 * s_ui;
		io.Fonts->AddFontDefault(&fc);
	}
	static const ImWchar digits[] = { '0', '9', 0 };
	s_numbers = s_text ? load("seguisb.ttf", 28, digits) : nullptr;
	ImGuiStyle& st = ImGui::GetStyle();
	st = ImGuiStyle();
	ImGui::StyleColorsDark();
	st.WindowRounding = st.FrameRounding = st.GrabRounding = st.TabRounding = 4;
	st.Colors[ImGuiCol_WindowBg].w = .94f;
	st.ScaleAllSizes(s_ui);
	if (s_ready) ImGui_ImplOpenGL3_CreateFontsTexture();
}

static void labels(const World& f, int w, int h)
{
	ImDrawList* d = ImGui::GetBackgroundDrawList();
	const Camera& c = hd_camera();
	for (const Label& l : f.battle->labels) {
		float u, v, far_;
		if (!camera_project(c, l.x, l.y, 0, u, v, far_)) continue;
		const float size = s_text ? roundf(std::clamp(20.f * h / 996 * c.dist / far_, 13.f, 64.f)) : std::clamp(20.f * h / 996 * c.dist / far_, 11.f, 60.f);
		const float X = floorf(u * w), Y = floorf(v * h);
		char t[16];
		sprintf_s(t, "%d", l.n);
		ImFont* font = s_numbers ? s_numbers : ImGui::GetFont();
		const ImVec2 e = font->CalcTextSizeA(size, 1e9f, 0, t);
		const float a = std::max(floorf(e.x / 2 + size * .4f), size * .95f), b = floorf(size * .56f), k = std::max(size / 14, 1.f);
		bool seen = true;
		for (int i = 0; i < 4 && seen; i++) seen = picture_is_map((X + (i & 1 ? a : -a)) / w, (Y + (i & 2 ? b : -b)) / h);
		if (!seen) continue;
		const ImU32 col = (l.col & 0xffffff) | 0xe0000000;
		d->AddRectFilled(ImVec2(X - a - k, Y - b - k), ImVec2(X + a + k, Y + b + 4 * k), IM_COL32(0, 0, 0, 150), 4 * k);
		d->AddRectFilledMultiColor(ImVec2(X - a, Y - b), ImVec2(X + a, Y + b), col, col, (col >> 1 & 0x7f7f7f) | 0xe0000000, (col >> 1 & 0x7f7f7f) | 0xe0000000);
		d->AddRect(ImVec2(X - a, Y - b), ImVec2(X + a, Y + b), IM_COL32(236, 214, 140, 230), 2 * k, 0, k);
		d->AddRectFilled(ImVec2(X - a, Y + b + k), ImVec2(X - a + 2 * a * l.hp, Y + b + 3 * k), l.hp > .5f ? IM_COL32(110, 220, 70, 255) : l.hp > .25f ? IM_COL32(235, 190, 50, 255) : IM_COL32(230, 70, 50, 255));
		d->AddText(font, size, ImVec2(floorf(X - e.x / 2) + k, floorf(Y - e.y / 2) + k), IM_COL32(0, 0, 0, 200), t);
		d->AddText(font, size, ImVec2(floorf(X - e.x / 2), floorf(Y - e.y / 2)), IM_COL32(255, 252, 240, 255), t);
	}
}

// The labels of a mod: as large as the game's picture is, over their things wherever the camera has them, the nearest on top.
// Where two would cover each other the one further away moves up.
static void tags(const World& f, float k)
{
	static std::shared_ptr<const Tags> up;
	static GLuint tex;
	const Tags& t = *f.tags;
	if (up != f.tags) {
		up = f.tags;
		glDeleteTextures(1, &tex), glCreateTextures(GL_TEXTURE_2D, 1, &tex);
		glTextureStorage2D(tex, 1, GL_RGB8, TAGS_W, t.h);
		glTextureSubImage2D(tex, 0, 0, 0, TAGS_W, t.h, GL_BGRA, GL_UNSIGNED_BYTE, t.px.data());
		glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	}
	const Camera& c = hd_camera();
	const ImVec2 a(f.rx * k, f.ry * k), b((f.rx + f.rw) * k, (f.ry + f.rh) * k);
	struct Box { float x, y, w, h, far_; int pic; };
	std::vector<Box> all;
	for (const Tag& g : t.at) {
		float u, v, far_;
		if (!camera_project(c, g.ax, g.ay, land_height(f.map->land[f.z], g.ax, g.ay), u, v, far_)) continue;
		const float p = .5f / (tanf(c.fov / 2) * far_), W = t.pic[g.pic].w * k, H = t.pic[g.pic].h * k; // (a thing's picture stands there: camera_on_thing)
		u += (g.x - g.ax) * p / c.aspect, v -= (g.ay - g.y) * thing_height() * p;
		all.push_back({ a.x + u * (b.x - a.x) - W / 2, a.y + v * (b.y - a.y) - H / 2, W, H, far_, g.pic });
	}
	std::stable_sort(all.begin(), all.end(), [](const Box& p, const Box& q) { return p.far_ < q.far_; });
	for (size_t i = 1; i < all.size(); i++) {
		Box& o = all[i];
		const float y = o.y;
		for (size_t j = 0; j < i; j++)
			if (const Box& q = all[j]; o.x < q.x + q.w + k && q.x < o.x + o.w + k && o.y < q.y + q.h + k && q.y < o.y + o.h + k) o.y = q.y - o.h - 2 * k, j = (size_t)-1;
		if (y - o.y > 2.2f * o.h) o.y = y; // (too many)
	}
	ImDrawList* d = ImGui::GetBackgroundDrawList();
	d->PushClipRect(a, b);
	for (size_t i = all.size(); i--;) {
		const Box& o = all[i];
		const float x = roundf(o.x), y = roundf(o.y), e = 3 * k;
		if (x >= b.x || y >= b.y || x + o.w <= a.x || y + o.h <= a.y) continue;
		bool seen = true; // (no window over it)
		for (int n = 0; n < 4 && seen; n++) seen = picture_is_map(std::clamp(n & 1 ? x + o.w : x, a.x + 1, b.x - 2) / ImGui::GetIO().DisplaySize.x, std::clamp(n & 2 ? y + o.h : y, a.y + 1, b.y - 2) / ImGui::GetIO().DisplaySize.y);
		if (!seen) continue;
		d->AddRectFilled(ImVec2(x + e, y + o.h), ImVec2(x + o.w + e, y + o.h + e), IM_COL32(0, 0, 0, 110));
		d->AddRectFilled(ImVec2(x + o.w, y + e), ImVec2(x + o.w + e, y + o.h), IM_COL32(0, 0, 0, 110));
		const TagPic& p = t.pic[o.pic];
		d->AddImage((ImTextureID)(intptr_t)tex, ImVec2(x, y), ImVec2(x + o.w, y + o.h), ImVec2(0, (float)p.y / t.h), ImVec2((float)p.w / TAGS_W, (float)(p.y + p.h) / t.h));
	}
	d->PopClipRect();
}

void menu_frame(int w, int h, float fps, const World* on, float k) // (the renderer's thread) into the bound framebuffer
{
	if (rt_dlss5_came()) { // the player said yes to it: on, with what it needs
		cfg.dlss5 = 1;
		if (!cfg.dlss) cfg.dlss = 1;
		if (cfg.upscaler == 2) cfg.upscaler = 0;
		if (!g_menu) config_save();
	}
	const bool fight = on && on->battle && !on->battle->labels.empty(), named = on && !on->battle && on->tags;
	if (!g_menu && !fight && !named && !cfg.perf_overlay) return;
	std::lock_guard<std::mutex> l(s_mx);
	const float scale = std::clamp(h / 1080.f, 1.f, 4.f);
	const bool resize = !s_ready || scale != s_ui || s_text != cfg.clear_text;
	if (!s_ready) {
		ImGui::CreateContext();
		ImGui::GetIO().IniFilename = nullptr;
		ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_HasMouseCursors;
		fonts(scale);
		ImGui_ImplOpenGL3_Init("#version 460 core");
		s_ready = true;
	} else if (resize) fonts(scale);
	ImGuiIO& io = ImGui::GetIO();
	io.DisplaySize = ImVec2((float)w, (float)h);
	static LARGE_INTEGER last;
	LARGE_INTEGER q, hz;
	QueryPerformanceCounter(&q), QueryPerformanceFrequency(&hz);
	io.DeltaTime = std::clamp(float(q.QuadPart - last.QuadPart) / hz.QuadPart, 1e-4f, .2f);
	last = q;
	if (!g_test && g_hwnd) GetCursorPos(&s_mouse), ScreenToClient(g_hwnd, &s_mouse), s_mouse.x -= g_out_x, s_mouse.y -= g_out_y; // (the game looks at its messages 16 times a second)
	io.AddMousePosEvent((float)s_mouse.x, (float)s_mouse.y);
	io.MouseDrawCursor = g_menu && SDL_ShowCursor(SDL_QUERY) != SDL_ENABLE; // (the game hides it in the computer's turn)
	ImGui_ImplOpenGL3_NewFrame();
	io.Fonts->ClearTexData();
	ImGui::NewFrame();
	if (fight) labels(*on, w, h);
	if (named) tags(*on, k);
	if (cfg.perf_overlay) {
		char text[128];
		int n = sprintf_s(text, "%.0f fps   %.1f ms   %d x %d", fps, 1000 / std::max(fps, 1.f), w, h), w3, h3;
		if (hd_size(w3, h3); world_gpu_ms() > 0) sprintf_s(text + n, sizeof text - n, "   3D: %d x %d in %.1f ms", w3, h3, world_gpu_ms());
		// A draw list has no hit box and cannot take keyboard focus.
		auto* draw = ImGui::GetBackgroundDrawList();
		const ImVec2 size = ImGui::CalcTextSize(text);
		const float pad = 6 * scale;
		draw->AddRectFilled({pad, pad}, {size.x + 3*pad, size.y + 3*pad}, IM_COL32(0,0,0,190), 3*scale);
		draw->AddText({2*pad, 2*pad}, IM_COL32_WHITE, text);
	}
	if (!g_menu) { ImGui::Render(), ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); return; }
	ImGui::SetNextWindowPos(ImVec2(w * .5f, h * .5f), ImGuiCond_Appearing, ImVec2(.5f, .5f));
	bool open = true;
	if (ImGui::Begin(NAME, &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::TextDisabled("%.0f fps   Ctrl+O or Esc closes   Ctrl+Shift+O: HD on/off   Ctrl+Shift+F: fog of war", fps);
		ImGui::TextDisabled("%s", rt_status());
		static Config before; // (the first preset)
		static bool undo;
		ImGui::SetNextItemWidth(220 * s_ui);
		if (ImGui::BeginCombo("##preset", "Choose a graphics preset")) {
			const char* names[] = { "Classic", "Classic HD", "Remastered", "Cinematic", "Ultra" };
			for (int i = 0; i < 5; i++) if (ImGui::Selectable(names[i])) { if (!undo) before = cfg, undo = true; config_preset(i); }
			ImGui::EndCombo();
		}
		if (undo) {
			ImGui::SameLine();
			if (ImGui::Button("Undo")) cfg = before, undo = false;
		}
		if (const int which = rt_offer()) {
			if (ImGui::Button(which == 1 ? "Get NVIDIA DLSS (56 MB)" : "Get AMD FSR (55 MB)")) rt_get(which);
			ImGui::SameLine();
			ImGui::TextDisabled(which == 1 ? "Sharper and faster. Once, from NVIDIA's GitHub page, under NVIDIA's licence" : "Faster. Once, from AMD's GitHub page, under AMD's licence");
		}
		auto add_dlss5 = [] {
			if (!rt_no_dlss5()) return;
			if (ImGui::Button("Add DLSS 5 file...")) rt_get(3);
			ImGui::SameLine();
			ImGui::TextDisabled("Your own nvngx_dlssnr.dll: NVIDIA offers no download");
		};
		ImGui::PushItemWidth(320 * s_ui);
		if (ImGui::BeginTabBar("tabs")) {
			bool tab = false;
			for (int i = 0; i < N_OPTS; i++) {
				const Opt& o = OPTS[i];
				if (!o.key) {
					if (tab) ImGui::EndTabItem();
					tab = ImGui::BeginTabItem(o.label);
					if (tab && !strcmp(o.label, "DLSS 5")) add_dlss5();
					continue;
				}
				if (!tab) continue;
				ImGui::PushID(i); // (some labels are there twice)
				if (o.items) ImGui::Combo(o.label, &(cfg.*o.i), o.items);
				else if (o.i && o.lo == 0 && o.hi == 1) {
					bool b = cfg.*o.i != 0;
					if (ImGui::Checkbox(o.label, &b)) cfg.*o.i = b;
				} else if (o.i) ImGui::SliderInt(o.label, &(cfg.*o.i), (int)o.lo, (int)o.hi, "%d", ImGuiSliderFlags_AlwaysClamp);
				else ImGui::SliderFloat(o.label, &(cfg.*o.f), o.lo, o.hi, o.hi >= 20 ? "%.0f" : "%.2f", ImGuiSliderFlags_AlwaysClamp);
				if (o.help && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", o.help);
				ImGui::PopID();
				if (o.i == &Config::dlss5) add_dlss5();
			}
			if (tab) ImGui::EndTabItem();
			ImGui::EndTabBar();
		}
		ImGui::PopItemWidth();
		ImGui::Separator();
		if (ImGui::Button("Defaults")) {
			cfg = Config();
		}
		ImGui::SameLine();
		if (ImGui::Button("Close")) open = false;
		ImGui::SameLine();
		ImGui::TextDisabled("%s", "Saved when closed");
	}
	ImGui::End();
	if (!open) menu_open(false);
	ImGui::Render();
	ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
}
