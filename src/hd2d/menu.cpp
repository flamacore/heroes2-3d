// The settings menu (Ctrl+O): Dear ImGui over the finished picture, made from the table OPTS. The game's thread feeds it
// the window's messages, the renderer's draws it: one lock around both.
#include "gfx.h"
#include "rt.h"
#include "imgui.h"
#include "host.h"
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <mutex>
namespace hd {

bool g_menu;
static std::mutex s_mx;
static bool s_ready;
static ImFont* s_numbers;
static int s_text;
static float s_ui = 1;
static struct { int x, y; } s_mouse;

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

static void font_texture();
static void fonts(float scale)
{
	ImGuiIO& io = ImGui::GetIO();
	io.Fonts->Clear();
	s_ui = scale;
	s_text = cfg.clear_text;
	ImFontConfig fc;
	if (s_text) fc.OversampleV = 2, fc.RasterizerMultiply = 1.07f;
	auto load = [&](std::initializer_list<const char*> names, float pixels, const ImWchar* range) -> ImFont* { // the system's own
		const char* windows = getenv("windir");
		for (const char* n : names) {
			const std::string path = *n == '/' ? n : std::string(windows ? windows : "C:\\Windows") + "\\Fonts\\" + n;
			if (FILE* f = fopen(path.c_str(), "rb")) { fclose(f); return io.Fonts->AddFontFromFileTTF(path.c_str(), roundf(pixels * s_ui), &fc, range); }
		}
		return nullptr;
	};
	static const ImWchar latin[] = { 32, 0x17f, 0 };
	if (!load({ "segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf", "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
		"/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf", "/Library/Fonts/Arial.ttf", "/System/Library/Fonts/Core/Arial.ttf",
		"/system/fonts/Roboto-Regular.ttf", "/system/fonts/NotoSans-Regular.ttf" }, s_text ? 19.f : 18.f, latin)) {
		fc.SizePixels = 13 * s_ui;
		io.Fonts->AddFontDefault(&fc);
	}
	static const ImWchar digits[] = { '0', '9', 0 };
	s_numbers = s_text ? load({ "seguisb.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", "/System/Library/Fonts/Supplemental/Arial Bold.ttf", "/system/fonts/Roboto-Medium.ttf" }, 28, digits) : nullptr;
	ImGuiStyle& st = ImGui::GetStyle();
	st = ImGuiStyle();
	ImGui::StyleColorsDark();
	st.WindowRounding = st.FrameRounding = st.GrabRounding = st.TabRounding = 4;
	st.Colors[ImGuiCol_WindowBg].w = .94f;
	st.ScaleAllSizes(s_ui);
	font_texture();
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
		snprintf(t, sizeof t, "%d", l.n);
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

// Dear ImGui's triangles into the bound framebuffer. (Its own code for that wants more of OpenGL than all our systems have.)
static GLuint s_prog, s_verts, s_buf[2], s_font;
static void font_texture()
{
	unsigned char* px;
	int w, h;
	ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&px, &w, &h);
	glDeleteTextures(1, &s_font);
	s_font = gl_texture(GL_TEXTURE_2D, GL_RGBA8, w, h);
	glTextureParameteri(s_font, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTextureParameteri(s_font, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glTextureSubImage2D(s_font, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
	ImGui::GetIO().Fonts->SetTexID((ImTextureID)(intptr_t)s_font);
	ImGui::GetIO().Fonts->ClearTexData();
}
static void draw_menu()
{
	if (!s_prog) {
		s_prog = gl_program("menu", { { GL_VERTEX_SHADER, R"(
layout(location = 0) in vec4 a_at;
layout(location = 1) in vec4 a_col;
uniform vec2 u_size;
out vec2 v_uv, v_at;
out vec4 v_col;
void main() { v_at = a_at.xy, v_uv = a_at.zw, v_col = a_col; gl_Position = vec4(a_at.x / u_size.x * 2.0 - 1.0, 1.0 - a_at.y / u_size.y * 2.0, 0.0, 1.0); }
)" }, { GL_FRAGMENT_SHADER, R"(
in vec2 v_uv, v_at;
in vec4 v_col;
layout(binding = 0) uniform sampler2D u_pic;
uniform vec4 u_clip;
out vec4 o;
void main() { if (any(lessThan(v_at, u_clip.xy)) || any(greaterThanEqual(v_at, u_clip.zw))) discard; o = v_col * texture(u_pic, v_uv); }
)" } });
		glGenVertexArrays(1, &s_verts), glGenBuffers(2, s_buf);
	}
	ImGui::Render();
	const ImDrawData* d = ImGui::GetDrawData();
	glUseProgram(s_prog), glUniform2f(L(s_prog, "u_size"), d->DisplaySize.x, d->DisplaySize.y);
	glDisable(GL_DEPTH_TEST), glEnable(GL_BLEND), glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glBindVertexArray(s_verts);
	static std::vector<float> v; // (all floats: the Metal layer knows no others)
	for (int n = 0; n < d->CmdListsCount; n++) {
		const ImDrawList* l = d->CmdLists[n];
		v.clear();
		for (const ImDrawVert& p : l->VtxBuffer) {
			v.insert(v.end(), { p.pos.x, p.pos.y, p.uv.x, p.uv.y });
			for (int k = 0; k < 4; k++) v.push_back((p.col >> (8 * k) & 255) / 255.f);
		}
		glNamedBufferData(s_buf[0], v.size() * 4, v.data(), GL_STREAM_DRAW), glNamedBufferData(s_buf[1], l->IdxBuffer.Size * sizeof(ImDrawIdx), l->IdxBuffer.Data, GL_STREAM_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, s_buf[0]), glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_buf[1]);
		for (int k = 0; k < 2; k++) glEnableVertexAttribArray(k), glVertexAttribPointer(k, 4, GL_FLOAT, GL_FALSE, 32, (void*)(size_t)(k * 16));
		for (const ImDrawCmd& c : l->CmdBuffer) {
			glUniform4f(L(s_prog, "u_clip"), c.ClipRect.x, c.ClipRect.y, c.ClipRect.z, c.ClipRect.w);
			glBindTextureUnit(0, (GLuint)(intptr_t)c.GetTexID());
			glDrawElementsInstanced(GL_TRIANGLES, c.ElemCount, GL_UNSIGNED_SHORT, (void*)(size_t)(c.IdxOffset * sizeof(ImDrawIdx)), 1);
		}
	}
	glDisable(GL_BLEND);
}

void menu_frame(int w, int h, float fps, const World* on) // (the renderer's thread) into the bound framebuffer
{
	if (rt_dlss5_came()) { // the player said yes to it: on, with what it needs
		cfg.dlss5 = 1;
		if (!cfg.dlss) cfg.dlss = 1;
		if (cfg.upscaler == 2) cfg.upscaler = 0;
		if (!g_menu) config_save();
	}
	const bool fight = on && on->battle && !on->battle->labels.empty();
	if (!g_menu && !fight && !cfg.perf_overlay) return;
	std::lock_guard<std::mutex> l(s_mx);
	const float scale = std::clamp(h / (g_mobile ? 620.f : 1080.f), 1.f, 4.f); // (a phone is small, and fingers are large)
	const bool resize = !s_ready || scale != s_ui || s_text != cfg.clear_text;
	if (!s_ready) {
		ImGui::CreateContext();
		ImGui::GetIO().IniFilename = nullptr;
		ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_HasMouseCursors;
		fonts(scale);
		s_ready = true;
	} else if (resize) fonts(scale);
	ImGuiIO& io = ImGui::GetIO();
	io.DisplaySize = ImVec2((float)w, (float)h);
	static auto last = std::chrono::steady_clock::now();
	const auto q = std::chrono::steady_clock::now();
	io.DeltaTime = std::clamp(std::chrono::duration<float>(q - last).count(), 1e-4f, .2f);
	last = q;
	if (int x = s_mouse.x + g_out_x, y = s_mouse.y + g_out_y; !g_test) context_mouse(x, y), s_mouse = { x - g_out_x, y - g_out_y }; // (the game looks at its messages 16 times a second)
	io.AddMousePosEvent((float)s_mouse.x, (float)s_mouse.y);
	io.MouseDrawCursor = g_menu && SDL_ShowCursor(SDL_QUERY) != SDL_ENABLE; // (the game hides it in the computer's turn)
	ImGui::NewFrame();
	if (fight) labels(*on, w, h);
	if (cfg.perf_overlay) {
		char text[128];
		int n = snprintf(text, sizeof text, "%.0f fps   %.1f ms   %d x %d", fps, 1000 / std::max(fps, 1.f), w, h), w3, h3;
		if (hd_size(w3, h3); world_gpu_ms() > 0) snprintf(text + n, sizeof text - n, "   3D: %d x %d in %.1f ms", w3, h3, world_gpu_ms());
		// A draw list has no hit box and cannot take keyboard focus.
		auto* draw = ImGui::GetBackgroundDrawList();
		const ImVec2 size = ImGui::CalcTextSize(text);
		const float pad = 6 * scale;
		draw->AddRectFilled({pad, pad}, {size.x + 3*pad, size.y + 3*pad}, IM_COL32(0,0,0,190), 3*scale);
		draw->AddText({2*pad, 2*pad}, IM_COL32_WHITE, text);
	}
	if (!g_menu) { draw_menu(); return; }
	ImGui::SetNextWindowPos(ImVec2(w * .5f, h * .5f), ImGuiCond_Appearing, ImVec2(.5f, .5f));
	bool open = true;
	if (ImGui::Begin(NAME, &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::TextDisabled(g_mobile ? "%.0f fps" : "%.0f fps   Ctrl+O or Esc closes   Ctrl+Shift+O: HD on/off   Ctrl+Shift+F: fog of war", fps);
		if (*rt_status()) ImGui::TextDisabled("%s", rt_status());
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
				if (!config_shown(o)) continue;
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
			cfg = config_defaults();
		}
		ImGui::SameLine();
		if (ImGui::Button("Close")) open = false;
		ImGui::SameLine();
		ImGui::TextDisabled("%s", "Saved when closed");
	}
	ImGui::End();
	if (!open) menu_open(false);
	draw_menu();
}
}
