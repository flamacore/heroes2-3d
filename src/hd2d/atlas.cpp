// What goes from the game's thread to the renderer's: the game's own picture, what is in sight, and the pictures of what
// stands and lies on the map or the field: their place in one big texture, their solid pixels for the mouse, how deep each is.
#include "scene.h"
#include <chrono>
#include <mutex>
#include <unordered_map>
namespace hd {

double test_clock(double real);
double now()
{
	const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	return g_test ? test_clock(t) : t;
}
uint32_t scene_no() { static uint32_t no; return ++no; }

// ---------------------------------------------------------------- the game's picture and the scene
static std::mutex s_mx;
static std::shared_ptr<World> s_world;
static std::vector<uint32_t> s_pic;
static int s_pw, s_ph;
static uint32_t s_pno;
static bool s_pmap, s_reset;
static double s_hold; // since when the atlas starts over: what is shown still has its old places, so its new pictures wait for the next scene
static std::vector<SprUpload> s_up;
static std::vector<std::pair<int, Shape>> s_newshapes;
bool g_map_shown, g_battle_shown, g_town_shown;

std::shared_ptr<World> scene_latest() { std::lock_guard<std::mutex> l(s_mx); return s_world; }
void scene_publish(std::shared_ptr<World> w) { std::lock_guard<std::mutex> l(s_mx); s_world = std::move(w), s_hold = 0; }
bool scene_picture(uint32_t& no, int& w, int& h, bool& map, void (*take)(const uint32_t*, int, int))
{
	std::lock_guard<std::mutex> l(s_mx);
	if (no == s_pno) return false;
	no = s_pno, w = s_pw, h = s_ph, map = s_pmap;
	take(s_pic.data(), w, h);
	return true;
}
void scene_uploads(std::vector<SprUpload>& out, std::vector<std::pair<int, Shape>>& shapes, bool& reset)
{
	std::lock_guard<std::mutex> l(s_mx);
	if (reset = false; s_hold && now() - s_hold < 1) return;
	out.swap(s_up), shapes.swap(s_newshapes), reset = s_reset;
	s_up.clear(), s_newshapes.clear(), s_reset = false;
}
void record_picture(const uint32_t* px, int w, int h, int pitch)
{
	bool shown = false;
	std::lock_guard<std::mutex> l(s_mx);
	s_pic.resize((size_t)w * h);
	for (int y = 0; y < h; y++) memcpy(&s_pic[(size_t)y * w], (const char*)px + (size_t)y * pitch, (size_t)w * 4);
	if (s_world) {
		const World& o = *s_world;
		for (int y = o.ry + 4; y < std::min(o.ry + o.rh, h) && !shown; y += 9)
			for (int x = o.rx + 4; x < std::min(o.rx + o.rw, w); x += 7) if (const uint32_t c = s_pic[(size_t)y * w + x] & 0xffffff; !(c & 0xff00) && c && (c & 255) == c >> 16) { shown = true; break; } // (dimmed behind a window, too)
	}
	s_pw = w, s_ph = h, s_pmap = shown, s_pno++;
	g_battle_shown = shown && s_world->battle, g_town_shown = shown && s_world->town, g_map_shown = shown && !g_battle_shown && !g_town_shown;
}
bool picture_is_map(float x, float y) // nothing of the interface there
{
	std::lock_guard<std::mutex> l(s_mx);
	const int X = (int)(x * s_pw), Y = (int)(y * s_ph);
	return X >= 0 && Y >= 0 && X < s_pw && Y < s_ph && s_pmap && (s_pic[(size_t)Y * s_pw + X] & 0xffffff) == KEY;
}

// ---------------------------------------------------------------- the atlas
static std::unordered_map<uint32_t, std::vector<bool>> s_masks; // (pic_key) their solid pixels, from the top
static int s_sx, s_sy, s_sh, s_sl;
int g_atlas_gen;
std::atomic<int> g_atlas_layers{ ATLAS_LAYERS };
static bool try_place(int w, int h, Img& m)
{
	if (s_sx + w > ATLAS) s_sx = 0, s_sy += s_sh, s_sh = 0;
	if (s_sy + h > ATLAS) s_sx = s_sy = s_sh = 0, s_sl++;
	if (s_sl >= g_atlas_layers) return false;
	m.u = s_sx, m.v = s_sy, m.layer = s_sl;
	s_sx += w, s_sh = std::max(s_sh, h);
	return true;
}
static void place(int w, int h, Img& m)
{
	if (try_place(w, h, m)) return;
	logf("sprite atlas full (%u pictures): starting over", (unsigned)s_masks.size());
	s_masks.clear(), s_sx = s_sy = s_sh = s_sl = 0, g_atlas_gen++;
	{ std::lock_guard<std::mutex> l(s_mx); s_up.clear(), s_reset = true, s_hold = now(); }
	try_place(w, h, m);
}
// fire and magic: bright and strongly coloured (the shader has the same rule)
static bool glows(uint32_t c)
{
	const int r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255, hi = std::max({ r, g, b }), lo = std::min({ r, g, b });
	return hi > 170 && hi - lo > 90 && !(r > 150 && g < 60 && b < 60);
}
bool atlas_solid(const Spr& s, int x, int y)
{
	if (s.fx & 128) x = s.w - 1 - x;
	if (x < 0 || y < 0 || x >= s.w || y >= s.h) return false;
	const auto m = s_masks.find(pic_key(s.u, s.v, s.layer));
	return m != s_masks.end() && m->second.size() == (size_t)s.w * s.h && m->second[(size_t)(s.h - 1 - y) * s.w + x];
}
Img atlas_add(const uint32_t* px, int w, int h, uint32_t flag)
{
	Img m;
	if (w < 1 || h < 1 || w > ATLAS / 2 || h > ATLAS / 2) return m; // (a mod's: nothing)
	m.w = w, m.h = h;
	place(w + 2, h + 2, m);
	SprUpload up{ m.u, m.v, uint16_t(w + 2), uint16_t(h + 2), m.layer, std::vector<uint32_t>((size_t)(w + 2) * (h + 2)) };
	m.u++, m.v++;
	auto& mask = s_masks[pic_key(m.u, m.v, m.layer)];
	mask.assign((size_t)w * h, false);
	uint32_t sum[3] = {};
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			const uint32_t c = px[(size_t)y * w + x];
			up.px[(size_t)(y + 1) * up.w + x + 1] = c, mask[(size_t)y * w + x] = c >> 24 > 127;
			if (c >> 24 > 60 && c != flag && glows(c)) m.ex += x, m.ey += h - 1 - y, m.emit++, sum[0] += c & 255, sum[1] += c >> 8 & 255, sum[2] += c >> 16 & 255;
		}
	if (m.emit) {
		m.ex /= m.emit, m.ey /= m.emit;
		for (int k = 0; k < 3; k++) m.glow |= (uint32_t)(sum[k] / m.emit) << (8 * k);
	}
	std::lock_guard<std::mutex> l(s_mx);
	s_up.push_back(std::move(up));
	return m;
}

// ---------------------------------------------------------------- how deep a picture is
// The game's masks tell which tiles a thing stands on; the picture shows its front, and its top above that. So a pixel's
// place is known but for how it is shared between depth and height: from the front edge on the ground it leans back, to
// the middle of the blocked tiles at the top. Its back, which the picture can't show, goes down behind that: for shadows.
struct Column { float base, mid, back, top; bool any, stands; };
int shape_make(int W, int H, bool flat, const int* lo, const int* hi, const std::function<bool(int, int)>& solid)
{
	Shape s;
	s.w = W, s.h = H;
	Column c[SHAPE] = {};
	for (int i = 0; i < SHAPE; i++) {
		const int x0 = std::min(i * W / SHAPE, W - 1), x1 = std::max(x0 + 1, (i + 1) * W / SHAPE);
		int low = H, top = -1;
		for (int x = x0; x < x1; x++)
			for (int u = 0; u < H; u++) if (solid(x, u)) low = std::min(low, u), top = std::max(top, u);
		const int t = std::clamp((x0 + x1) / 64, 0, std::max(W / 32 - 1, 0));
		if (!(c[i].any = top >= 0)) continue;
		c[i].top = top + 1.f;
		if (hi[t] < lo[t]) continue;
		const float d0 = lo[t] * 32.f, d1 = (hi[t] + 1) * 32.f;
		if (low >= d1) continue;
		c[i].stands = true;
		c[i].base = std::clamp((float)low, d0, d1 - 8);
		c[i].back = d1 - c[i].base;
		c[i].mid = std::min(c[i].back / 2, (c[i].top - c[i].base) * .45f);
	}
	int stands = 0;
	for (const Column& q : c) stands += q.stands;
	for (int i = 0; i < SHAPE; i++) { // what hangs over or has no block at all
		if (!c[i].any || c[i].stands) continue;
		if (!stands) { int low = 0; for (; low < H && !solid(std::min(i * W / SHAPE, W - 1), low);) low++; c[i].base = (float)std::min(low, (int)c[i].top), c[i].mid = 4, c[i].back = 12; continue; }
		int a = i, b = i;
		while (a >= 0 && !c[a].stands) a--;
		while (b < SHAPE && !c[b].stands) b++;
		const Column &p = c[a >= 0 ? a : b], &q = c[b < SHAPE ? b : a];
		const float t = a >= 0 && b < SHAPE ? float(i - a) / (b - a) : 0;
		c[i].base = p.base + (q.base - p.base) * t, c[i].mid = p.mid + (q.mid - p.mid) * t, c[i].back = p.back + (q.back - p.back) * t;
	}
	Column e[SHAPE];
	for (int i = 0; i < SHAPE; i++) { // no steps between neighbours
		float sum[3] = {}, n = 0;
		for (int k = std::max(i - 2, 0); k <= std::min(i + 2, SHAPE - 1); k++) if (c[k].any) sum[0] += c[k].base, sum[1] += c[k].mid, sum[2] += c[k].back, n++;
		e[i] = c[i];
		if (n) e[i].base = sum[0] / n, e[i].mid = sum[1] / n, e[i].back = sum[2] / n;
		else e[i].base = (float)H;
	}
	float wall[SHAPE] = {}; // the front without its porches and steps: those are low, the roof above goes straight on
	for (int i = 0; i < SHAPE; i++) {
		float n = 0;
		const int r = std::min({ 7, i, SHAPE - 1 - i }); // (as much on both sides: what runs slantwise keeps its line)
		for (int k = i - r; k <= i + r; k++) if (c[k].any) wall[i] += e[k].base, n++;
		wall[i] = n ? wall[i] / n : e[i].base;
	}
	float foot = 1e9f;
	for (int i = 0; i < SHAPE; i++) if (c[i].any && (c[i].stands || !stands)) foot = std::min(foot, e[i].base);
	s.foot = (uint16_t)(foot < 1e9f ? foot + .5f : 0);
	for (int j = 0; j < SHAPE; j++)
		for (int i = 0; i < SHAPE; i++) {
			const float u = (j + .5f) * H / SHAPE;
			const Column& q = e[i];
			float a = u, b = u;
			if (!flat && u > q.base) {
				const float t = std::min((u - q.base) / std::max(q.top - q.base, 1.f), 1.f);
				a = std::min(q.base + (wall[i] - q.base) * std::min((u - q.base) / 48, 1.f) + q.mid * t, u);
				b = std::max(q.base + q.back - (q.back - q.mid) * t, a);
			}
			const float v[3] = { a, b, q.base };
			for (int k = 0; k < 3; k++) s.d[j * SHAPE + i][k] = (uint8_t)std::clamp(v[k] + .5f, 0.f, 255.f);
		}
	return shape_add(s);
}
Shape g_shapes[MAX_SHAPES];
static int s_shape_n;
int shape_add(const Shape& s)
{
	const int n = s_shape_n++;
	std::lock_guard<std::mutex> l(s_mx);
	s_newshapes.push_back({ shape_slot(n), g_shapes[shape_slot(n)] = s });
	return n;
}
bool shape_live(int n) { return n >= s_shape_n - MAX_SHAPES + 64; }

const Spr* scene_hit(const World& w, const Camera& c, float u, float v, float& x, float& y)
{
	const Land& l = w.map->land[w.z];
	for (size_t i = w.spr.size(); i-- > (size_t)w.flats;) { // the nearest first
		const Spr& s = w.spr[i];
		if (s.fx & (FX_FLAT | FX_PATH) || s.shape >= MAX_SHAPES) continue;
		const Shape& q = g_shapes[s.shape];
		float px, up, far_;
		if (!camera_on_thing(c, s.ax, s.ay, land_height(l, s.ax, s.ay), u, v, px, up, far_)) continue;
		px += s.ax - s.x, up += s.y - s.ay;
		const int X = (int)floorf(s.fx & 128 ? q.w - px : px) - s.ox, U = (int)floorf(up) - s.oy;
		if (X < 0 || U < 0 || X >= s.w || U >= s.h) continue;
		const auto m = s_masks.find(pic_key(s.u, s.v, s.layer));
		if (m == s_masks.end() || m->second.size() != (size_t)s.w * s.h || !m->second[(size_t)(s.h - 1 - U) * s.w + X]) continue;
		x = s.x + px, y = s.y - up;
		const int tx = (int)floorf(x / 32), ty = (int)floorf(y / 32);
		return tx >= 0 && ty >= 0 && tx < w.map->w && ty < w.map->h && !w.fog[(size_t)ty * w.map->w + tx] ? &s : nullptr;
	}
	return nullptr;
}
}
