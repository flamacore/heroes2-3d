// Towns in 3D. The game draws a town as one painting with its buildings' pictures over it, all flat. Here each of them gets a
// depth: the painting from a map made by hand (tools/hd2d/towns.py -> towns.bin), a building from where its foot stands in it. Seen
// from the painter's own place that looks exactly as painted; the camera moves a little around it, light, shadows, water and
// smoke are real. What is in it comes from the game's side: src/fheroes2/hd2d/hd2d_town.cpp.
#include "gfx.h"
#include "rt.h"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG // (its zlib)
#define STBI_NO_STDIO
#pragma warning(push, 0)
#pragma warning(disable : 4505)
#include <stb/stb_image.h>
#pragma warning(pop)
#include <algorithm>
#include <cmath>
#include <unordered_map>
namespace hd {
extern const uint32_t TOWNS_BIN[]; // towns_data.cpp

constexpr int TOWNS = 6; // knight, barbarian, sorceress, warlock, wizard, necromancer
constexpr int PANEL = 224, PANEL_W = 640; // the interface under the painting
constexpr float FAR_ROW = -137, MID = TOWN_W / 2; // the painting's rows: where the ground would end in the distance
constexpr float F = TOWN_F;
// ---------------------------------------------------------------- the painter's camera
TownView town_view(int rw, int rh)
{
	TownView v;
	v.s = std::max(std::min(rw / (float)TOWN_W, (rh - PANEL) * 1.12f / TOWN_H), .1f); // as wide as the window, where that puts only a little of its foreground behind the panel
	v.row = rh / 2.f / v.s;
	const float p = atanf((v.row - FAR_ROW) / F);
	v.sin = sinf(p), v.cos = cosf(p), v.eye = v.cos * (TOWN_H - FAR_ROW);
	return v;
}
static float ground_at(float y) { return (TOWN_H - FAR_ROW) / (std::max(y, -100.f) - FAR_ROW); } // how far away: 1 at the painting's lower edge
void town_spot(const TownView& v, float x, float y, float d, float o[3]) // a point of the painting, that deep: its place (= TOWN_LIB)
{
	const float X = (x - MID) * d, Y = (v.row - y) * d, Z = F * d;
	o[0] = MID + X, o[1] = -Y * v.sin - Z * v.cos, o[2] = v.eye + Y * v.cos - Z * v.sin;
}
static double s_open; // (the renderer's clock)
Camera town_camera(const World& w, double now) // around a point in the town's middle; at rest exactly where the painter was
{
	const TownView v = town_view(w.rw, w.rh);
	static float mx, my;
	static double last;
	const float dt = (float)std::clamp(now - last, 0., .1), t = (float)fmod(now, 36000.), k = (float)std::clamp((now - s_open) / 3.2, 0., 1.), in = (1 - k) * (1 - k) * (1 - k);
	last = now;
	mx += (std::clamp(g_mouse_u, 0.f, 1.f) - .5f - mx) * (1 - expf(-dt * 1.6f)), my += (std::clamp(g_mouse_v, 0.f, 1.f) - .5f - my) * (1 - expf(-dt * 1.6f));
	Camera c;
	const float D = F * 1.3f;
	c.fov = 2 * atanf(w.rh / 2.f / (F * v.s)), c.aspect = (float)w.rw / w.rh;
	c.tx = MID, c.ty = -v.cos * D, c.tz = v.eye - v.sin * D, c.dist = D * (1 - .10f * in);
	c.yaw = cfg.town_sway * (.021f * sinf(t * .105f) + .008f * sinf(t * .239f + 1.7f)) + cfg.town_follow * mx * -.052f - in * .05f;
	c.pitch = asinf(v.sin) + cfg.town_sway * (.006f + .006f * sinf(t * .083f)) + cfg.town_follow * (.5f - my) * .012f;
	return c;
}

// ---------------------------------------------------------------- the painting and how deep it is
static float hash(int x, int y) { uint32_t n = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u; n = (n ^ n >> 13) * 1274126177u; return ((n ^ n >> 16) & 0xffff) / 65535.f; }
static float noise(float x, float y)
{
	const int i = (int)floorf(x), j = (int)floorf(y);
	float u = x - i, v = y - j;
	u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
	const float a = hash(i, j), b = hash(i + 1, j), c = hash(i, j + 1), d = hash(i + 1, j + 1);
	return (a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v;
}
static float ease(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }
struct C3 { float c[3]; };
static C3 rgb(uint32_t p) { return { { (float)(p & 255), (float)(p >> 8 & 255), (float)(p >> 16 & 255) } }; }
static uint32_t pack(const C3& c) { uint32_t o = 0xff000000; for (int i = 0; i < 3; i++) o |= (uint32_t)std::clamp(c.c[i] + .5f, 0.f, 255.f) << (8 * i); return o; }

// A building's windows (tools/lamps.py): each pixel's lamp, 128 .. 255 by who lives there; where each is
static void light_up(const TownLand& land, int id, int w, int h, std::vector<uint8_t>& lamp, std::vector<TownGlow>* glow)
{
	lamp.assign((size_t)w * h, 0);
	int last = -1;
	for (const TownLamp& l : land.lamps) if (l.id == id && l.x >= 0 && l.y >= 0 && l.x + l.len <= w && l.y < h) {
		memset(&lamp[(size_t)l.y * w + l.x], 128 + l.who / 2, l.len);
		if (!glow) continue;
		if (l.n != last) last = l.n, glow->push_back({ 0, 0, 0, 0x4aa8ff, true });
		TownGlow& g = glow->back();
		g.x = (g.x * g.n + (l.x + l.len * .5f) * l.len) / (g.n + l.len), g.y = (g.y * g.n + (l.y + .5f) * l.len) / (g.n + l.len), g.n += l.len;
	}
}
static std::vector<uint8_t> data_of(int type) // TOWNS_BIN: where each town's part begins, then the parts, each a zlib stream
{
	std::vector<uint8_t> o;
	const uint32_t* at_ = TOWNS_BIN;
	o.resize(10 + TOWN_W * TOWN_H * 6 + (1 << 18));
	const int n = stbi_zlib_decode_buffer((char*)o.data(), (int)o.size(), (const char*)TOWNS_BIN + at_[type], at_[type + 1] - at_[type]);
	o.resize(n < 10 + TOWN_W * TOWN_H * 6 ? 0 : n);
	return o;
}
static void smooth_out(const std::vector<uint32_t>& art, std::vector<uint32_t>& out, int w, int h) // few colours were made more with dots: smoothed, where they aren't edges
{
	out.resize(art.size());
	for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
		const C3 m = rgb(art[(size_t)y * w + x]);
		C3 s = {};
		float all = 0;
		for (int k = 0; k < 9; k++) {
			const C3 q = rgb(art[(size_t)std::clamp(y + k / 3 - 1, 0, h - 1) * w + std::clamp(x + k % 3 - 1, 0, w - 1)]);
			const float a = q.c[0] - m.c[0], b = q.c[1] - m.c[1], c = q.c[2] - m.c[2], g = (k == 4 ? 1.f : .55f) / (1 + (a * a + b * b + c * c) * .0011f);
			for (int j = 0; j < 3; j++) s.c[j] += q.c[j] * g;
			all += g;
		}
		for (float& v : s.c) v /= all;
		out[(size_t)y * w + x] = pack(s);
	}
}
// The maps go on around the painting: mirrored at its sides, with ground made of a clean piece of its own below.
std::shared_ptr<const TownLand> make_town(int type, const uint32_t* base, const uint32_t* art_, const uint8_t* over)
{
	const std::vector<uint8_t> d = data_of(type);
	if (d.empty()) { logf("town %d: no depth for it", type); return nullptr; }
	auto L = std::make_shared<TownLand>();
	constexpr int N = TOWN_W * TOWN_H, M = TOWN_MW * TOWN_MH;
	const uint16_t* patch = (const uint16_t*)d.data();
	const uint8_t *lo = d.data() + 10, *hi = lo + N, *fx = hi + 3 * N, *fy = fx + N;
	std::vector<uint8_t> sky(hi + N, hi + 2 * N), water(hi + 2 * N, hi + 3 * N);
	const std::vector<uint32_t> art(art_, art_ + N), alone(base, base + N);
	std::vector<uint32_t> clean, ground;
	std::vector<uint16_t> deep(N);
	for (int i = 0; i < N; i++) deep[i] = (uint16_t)((lo[i] | hi[i] << 8) + (i >= TOWN_W ? deep[i - TOWN_W] : 0));
	for (int y = 0, z = 0; y < TOWN_H; y++) { // what the game laid on the ground: as deep as that is in this row, whatever tree stood there
		std::vector<uint16_t> row(&deep[(size_t)y * TOWN_W], &deep[(size_t)y * TOWN_W] + TOWN_W);
		std::nth_element(row.begin(), row.begin() + TOWN_W / 2, row.end());
		z = std::max<int>(row[TOWN_W / 2], z - 580); // (no steeper, it would be an edge)
		for (int i = y * TOWN_W; i < (y + 1) * TOWN_W; i++) if (over[i] & TOWN_LIES) deep[i] = !(over[i] & TOWN_FLAT) && z > 13107 && deep[i] > z - 4600 ? deep[i] : (uint16_t)z, /* (far away the hills under it stay) */ sky[i] = 0, water[i] = over[i] & TOWN_WET ? 255 : 0;
	}
	for (int k = 0; k < 2; k++) { const auto was = water; for (int y = 1; y < TOWN_H; y++) for (int x = 1; x < TOWN_W - 1; x++) if (const int i = y * TOWN_W + x, d = y < TOWN_H - 1 ? TOWN_W : 0; over[i]) water[i] = (uint8_t)((was[i] * 4 + (was[i - 1] + was[i + 1] + was[i - TOWN_W] + was[i + d]) * 2 + was[i - TOWN_W - 1] + was[i - TOWN_W + 1] + was[i + d - 1] + was[i + d + 1]) / 16); }
	smooth_out(art, clean, TOWN_W, TOWN_H), smooth_out(alone, ground, TOWN_W, TOWN_H);
	std::vector<uint8_t> lamp(N);
	L->lamps.resize((d.size() - 10 - N * 6) / sizeof(TownLamp)), memcpy(L->lamps.data(), d.data() + 10 + N * 6, L->lamps.size() * sizeof(TownLamp));
	light_up(*L, 255, TOWN_W, TOWN_H, lamp, &L->glow);
	// the clean ground: three pieces around each point, by their place in a grid of triangles (after Heitz and Neyret)
	const float px0 = patch[0], py0 = patch[1], pw = patch[2] - px0, ph = patch[3] - py0, R = std::min(pw, ph) * .62f;
	C3 mean = {};
	for (int y = 0; y < (int)ph; y++) for (int x = 0; x < (int)pw; x++) { const C3 q = rgb(ground[(size_t)(py0 + y) * TOWN_W + (int)px0 + x]); for (int j = 0; j < 3; j++) mean.c[j] += q.c[j] / ((int)pw * (int)ph); }
	auto pieces = [&](float x, float y) {
		const float qx = x / R, qy = y / R, sx = qx - .57735f * qy, sy = 1.1547f * qy;
		const int i = (int)floorf(sx), j = (int)floorf(sy);
		const float f = sx - i, g = sy - j;
		const int v[3][2] = { { i + (f + g < 1 ? 0 : 1), j + (f + g < 1 ? 0 : 1) }, { i + 1, j }, { i, j + 1 } };
		const float b[3] = { f + g < 1 ? 1 - f - g : f + g - 1, f + g < 1 ? f : 1 - g, f + g < 1 ? g : 1 - f };
		C3 s = {};
		float all = 0;
		for (int k = 0; k < 3; k++) {
			float dx = x - (v[k][0] + .5f * v[k][1]) * R, dy = y - .866f * v[k][1] * R;
			if (hash(v[k][0], v[k][1] + 9000) > .5f) dx = -dx;
			auto fold = [](float a, float n) { a = fabsf(fmodf(fabsf(a), 2 * n) - n); return n - a; }; // stays inside
			const float u = px0 + fold(pw * (.3f + .4f * hash(v[k][0], v[k][1])) + dx, pw - 1), w_ = py0 + fold(ph * (.3f + .4f * hash(v[k][0] + 57, v[k][1])) + dy, ph - 1);
			const C3 q = rgb(ground[(size_t)std::clamp((int)w_, 0, TOWN_H - 1) * TOWN_W + std::clamp((int)u, 0, TOWN_W - 1)]);
			const float w = powf(std::max(b[k], 0.f), 5) + 1e-6f;
			for (int c = 0; c < 3; c++) s.c[c] += q.c[c] * w;
			all += w;
		}
		for (float& c : s.c) c /= all;
		return s;
	};
	C3 low[TOWN_W], pond = {}; // the painting's lowest rows, wide: the ground below starts in their colour; its water's
	float ponds = 0;
	for (int i = N - TOWN_W * 40; i < N; i++) if (water[i] > 200) { const C3 q = rgb(clean[i]); for (int j = 0; j < 3; j++) pond.c[j] += q.c[j]; ponds++; }
	for (float& c : pond.c) c /= std::max(ponds, 1.f);
	for (int x = 0; x < TOWN_W; x++) {
		C3 s = {};
		int n = 0;
		for (int k = -50; k <= 50; k += 4) for (int y = TOWN_H - 14; y < TOWN_H; y += 3) if (const size_t i = (size_t)y * TOWN_W + std::clamp(x + k, 0, TOWN_W - 1); water[i] < 40) { const C3 q = rgb(clean[i]); for (int j = 0; j < 3; j++) s.c[j] += q.c[j]; n++; }
		if (n) for (float& c : s.c) c /= n; else s = mean;
		low[x] = s;
	}
	L->paint.resize(M), L->sky.assign(M, 0), L->deep.resize((size_t)M * 4), L->flow.assign((size_t)M * 4, 0);
	std::vector<float> fill((size_t)M * 4);
	double up[4] = {}, lw[4] = {}, gr[4] = {};
	for (int Y = 0; Y < TOWN_MH; Y++) for (int X = 0; X < TOWN_MW; X++) {
		const size_t o = (size_t)Y * TOWN_MW + X;
		int x = X - TOWN_X0, y = Y - TOWN_Y0;
		const int rx = x, ry = y;
		x = x < 0 ? -1 - x : x >= TOWN_W ? 2 * TOWN_W - 1 - x : x, x = std::clamp(x, 0, TOWN_W - 1);
		y = std::clamp(y < 0 ? -1 - y : y, 0, TOWN_H - 1);
		const size_t i = (size_t)y * TOWN_W + x;
		uint32_t c = clean[i];
		float z = deep[i] / 65535.f, s = sky[i] / 255.f, w = water[i] / 255.f;
		if (ry >= TOWN_H - 16) { // ground of our own; a pond that reaches the lower edge goes on in it
			const float n = noise(rx / 11.f, ry / 6.f) * .6f + noise(rx / 4.f, ry / 3.f) * .4f, g = ground_at((float)ry), below = ease(TOWN_H, TOWN_H + 72, (float)ry);
			if (ry >= TOWN_H) {
				const float x2 = MID + (rx - MID) * g + (n - .5f) * std::min(ry - TOWN_H, 24) * .5f;
				const int xs = (int)(x2 < 0 ? -1 - x2 : x2 >= TOWN_W ? 2 * TOWN_W - 1 - x2 : x2);
				w = water[(size_t)(TOWN_H - 3) * TOWN_W + std::clamp(xs, 0, TOWN_W - 1)] / 255.f;
			}
			if (const float a = ease(TOWN_H - 16.f, TOWN_H, ry + (n - .5f) * 16); a > 0) {
				C3 q = pieces((rx - MID) * g + 3000, (ry - TOWN_H) * 1.15f + 2000), p = rgb(c);
				for (int j = 0; j < 3; j++) { const float t = std::clamp(low[x].c[j] / std::max(mean.c[j], 1.f), .55f, 1.6f); q.c[j] *= t + (1 - t) * below; q.c[j] += (pond.c[j] * (.94f + .12f * n) - q.c[j]) * w; p.c[j] += (q.c[j] - p.c[j]) * a; }
				c = pack(p);
			}
			if (ry >= TOWN_H - 1) z = log2f(ground_at((float)ry)) / 5;
		}
		L->paint[o] = c;
		L->deep[o * 4] = (uint16_t)(std::clamp(z * .9f + .05f, 0.f, 1.f) * 65535), L->deep[o * 4 + 1] = (uint16_t)(s * 65535), L->deep[o * 4 + 2] = (uint16_t)(w * 65535), L->deep[o * 4 + 3] = rx == x && ry == y ? lamp[i] * 257 : 0; // (nearer than 1, too)
		L->flow[o * 4] = ry < TOWN_H ? rx == x ? fx[i] : 255 - std::max<int>(fx[i], 1) : 128, L->flow[o * 4 + 1] = ry < TOWN_H ? fy[i] : 128;
		const C3 q = rgb(clean[i]);
		const float k = s > .97f ? 1.f : 0.f;
		const int out_ = rx < 0 ? -rx : rx - TOWN_W + 1; // (the sky doesn't go on mirrored: with clouds from elsewhere)
		const size_t i2 = (size_t)y * TOWN_W + (rx < 0 ? 480 + rx : rx >= TOWN_W ? rx - 480 : x);
		const float g = ease(2, 46, (float)out_), k2 = out_ > 0 && sky[i2] > 247 ? g : 0.f, k1 = k * (1 - (k2 > 0 ? g : 0.f));
		const C3 q2 = rgb(clean[i2]);
		for (int j = 0; j < 3; j++) fill[o * 4 + j] = q.c[j] * k1 + q2.c[j] * k2;
		fill[o * 4 + 3] = k1 + k2;
		if (rx == x && ry == y) { double* t = k > 0 ? y < 26 ? up : lw : s < .5f && y > 150 && w < .1f ? gr : nullptr; if (t) { for (int j = 0; j < 3; j++) t[j] += q.c[j]; t[3]++; } }
	}
	{
		auto z = [&](int i) { return (int)L->deep[(size_t)i * 4]; };
		// An edge is one step from a pixel to the next. Where the ground goes away steeply it's many alike: that stays in one piece
		for (int y = 2; y < TOWN_MH - 3; y++) for (int x = 2; x < TOWN_MW - 3; x++) for (int n : { 1, TOWN_MW }) {
			const int i = y * TOWN_MW + x, step = abs(z(i + n) - z(i));
			if (step < 600 || (step < 2500 && std::min(abs(z(i) - z(i - n)), abs(z(i + 2 * n) - z(i + n))) > step / 2)) continue;
			for (int b = std::max(y - 4, 0); b <= std::min(y + 4, TOWN_MH - 1); b++) for (int a = std::max(x - 4, 0); a <= std::min(x + 4, TOWN_MW - 1); a++) L->flow[((size_t)b * TOWN_MW + a) * 4 + 2] = 255;
		}
	}
	// What hides behind a hill's edge, for when the camera moves: the farther side goes on, mirrored, under the nearer one
	L->paint2 = L->paint, L->deep2 = L->deep;
	{
		constexpr int R = 40, T = 820; // px; in the depth's steps, 1.05 times as far
		std::vector<int> from(M, -1), todo;
		std::vector<uint8_t> far_(M);
		auto z = [&](int i) { return (int)L->deep[(size_t)i * 4]; };
		auto sky_ = [&](int i) { return L->deep[(size_t)i * 4 + 1] > 40000; };
		for (int i = 0; i < M; i++) L->deep2[(size_t)i * 4 + 1] = 65535;
		const int NEXT[4] = { 1, -1, TOWN_MW, -TOWN_MW };
		for (int i = TOWN_MW * 3; i < M - TOWN_MW * 3; i++) for (int n : NEXT) if (L->flow[(size_t)i * 4 + 2] && !sky_(i) && !sky_(i + n) && z(i + n) - z(i) > T) { if (from[i] < 0) from[i] = i + n, todo.push_back(i); far_[i + n] = 1; }
		for (int k = 0; k < 5; k++) { const std::vector<uint8_t> was = far_; for (int i = TOWN_MW + 1; i < M - TOWN_MW - 1; i++) if (was[i]) for (int n : NEXT) if (!far_[i + n] && !sky_(i + n) && z(i + n) - z(i) > -T / 2) far_[i + n] = (uint8_t)(k + 2); } // (the farther side's own rim comes first, also where it is an edge before something farther yet)
		for (int i : todo) if (far_[i]) from[i] = -1;
		todo.erase(std::remove_if(todo.begin(), todo.end(), [&](int i) { return far_[i] != 0; }), todo.end());
		size_t at_ = 0;
		for (int k = 0; k < R + 4; k++) for (const size_t end = todo.size(); at_ < end; at_++) {
			const int i = todo[at_], f = from[i];
			L->deep2[(size_t)i * 4 + 1] = k < R ? 0 : 65535;
			for (int n : NEXT) if (const int j = i + n; j >= 0 && j < M && from[j] < 0 && !far_[j] && !sky_(j) && z(f) - z(j) > T / 2) from[j] = f, todo.push_back(j);
		}
		std::vector<float> way((size_t)M * 4), sum; // to the edge, along x and y, and the depth there: smoothed, or the mirrored picture is a comb
		for (int i : todo) { const int f = from[i]; float* w = &way[(size_t)i * 4]; w[0] = (float)(f % TOWN_MW - i % TOWN_MW), w[1] = (float)(f / TOWN_MW - i / TOWN_MW), w[2] = (float)z(f), w[3] = 1; }
		for (int k = 0; k < 4; k++) {
			sum = way;
			for (int i : todo) if (i > 3 * TOWN_MW + 3 && i < M - 3 * TOWN_MW - 3) {
				float s[4] = {};
				for (int j = -3; j <= 3; j++) { const float* w = &sum[(size_t)(i + (k & 1 ? j * TOWN_MW : j)) * 4]; if (w[3] > 0 && fabsf(w[2] - sum[(size_t)i * 4 + 2]) < T * 2) for (int c = 0; c < 4; c++) s[c] += w[c]; }
				for (int c = 0; c < 3; c++) way[(size_t)i * 4 + c] = s[c] / s[3];
			}
		}
		for (int i : todo) {
			const float *w = &way[(size_t)i * 4], on = 2 + 3 / std::max(hypotf(w[0], w[1]), 1.f), fx_ = std::clamp(i % TOWN_MW + w[0] * on, 0.f, TOWN_MW - 1.01f), fy_ = std::clamp(i / TOWN_MW + w[1] * on, 0.f, TOWN_MH - 1.01f), u = fx_ - (int)fx_, v = fy_ - (int)fy_;
			const int q = (int)fy_ * TOWN_MW + (int)fx_;
			C3 s = {};
			float all = 0;
			size_t wet = from[i];
			for (int j = 0; j < 4; j++) if (const int p = q + (j & 1) + (j >> 1) * TOWN_MW; !sky_(p) && abs(z(p) - (int)w[2]) < T * 4) { const float g = (j & 1 ? u : 1 - u) * (j >> 1 ? v : 1 - v); const C3 c = rgb(L->paint[p]); for (int m = 0; m < 3; m++) s.c[m] += c.c[m] * g; all += g, wet = p; }
			if (all > .05f) { for (float& c : s.c) c /= all; L->paint2[i] = pack(s); } else L->paint2[i] = L->paint[from[i]];
			L->deep2[(size_t)i * 4] = (uint16_t)w[2], L->deep2[(size_t)i * 4 + 2] = L->deep[wet * 4 + 2];
		}
		for (int k = 5; k < 11; k++) { const std::vector<uint8_t> was = far_; for (int i = TOWN_MW + 1; i < M - TOWN_MW - 1; i++) if (was[i]) for (int n : NEXT) if (from[i + n] < 0 && !sky_(i + n) && !far_[i + n]) far_[i + n] = (uint8_t)(k + 2); }
		for (int i = 0; i < M; i++) if (far_[i] && from[i] < 0) L->deep2[(size_t)i * 4 + 1] = 0;
		for (int i = TOWN_MW * 6; i < M - TOWN_MW * 6; i++) if (far_[i] && far_[i] < 4 && from[i] < 0) { // along the outline the painter mixed the two: what's a little farther on instead
			C3 c = {};
			float all = 0;
			for (int b = -5; b <= 5; b++) for (int a = -5; a <= 5; a++) if (const int j = i + b * TOWN_MW + a; far_[j] > 3 && from[j] < 0 && abs(z(j) - z(i)) < T * 2) { const float g = 1.f / (1 + a * a + b * b); const C3 q = rgb(L->paint[j]); for (int m = 0; m < 3; m++) c.c[m] += q.c[m] * g; all += g; }
			if (all > 0) { for (float& m : c.c) m /= all; L->paint2[i] = pack(c); }
		}
		std::vector<int> on_, z2;
		for (int i = TOWN_MW * 6; i < M - TOWN_MW * 6; i++) if (from[i] >= 0 || (far_[i] && far_[i] < 9)) on_.push_back(i);
		for (int k = 0; k < 6; k++) { // and no step where the two parts of it meet: the light would show it
			z2.clear();
			for (int i : on_) {
				const int c = L->deep2[(size_t)i * 4];
				int sum_ = 0, n = 0;
				for (int j = -3; j <= 3; j++) if (const int q = L->deep2[(size_t)(i + (k & 1 ? j * TOWN_MW : j)) * 4]; abs(q - c) < T * 2) sum_ += q, n++;
				z2.push_back(sum_ / n);
			}
			for (size_t t = 0; t < on_.size(); t++) L->deep2[(size_t)on_[t] * 4] = (uint16_t)z2[t];
		}
		for (int k = 0; k < 4; k++) { // where it ends, its depth goes on a little, unseen
			std::vector<int> off;
			for (int i = TOWN_MW + 1; i < M - TOWN_MW - 1; i++) if (from[i] >= 0 && L->deep2[(size_t)i * 4 + 1] == 0) for (int n : NEXT) if (from[i + n] < 0 ? !far_[i + n] : L->deep2[(size_t)(i + n) * 4 + 1] > 0) { off.push_back(i); break; }
			for (int i : off) L->deep2[(size_t)i * 4 + 1] = 65535;
		}
	}
	if (!lw[3]) std::copy(up, up + 4, lw);
	for (int j = 0; j < 3; j++) L->up[j] = up[3] ? (float)(up[j] / up[3] / 255) : .05f, L->low[j] = lw[3] ? (float)(lw[j] / lw[3] / 255) : .06f, L->ground[j] = gr[3] ? (float)(gr[j] / gr[3] / 255) : .2f;
	// the sky alone: what stands before it filled with what is around, from coarse to fine
	std::vector<std::vector<float>> pyr{ fill };
	int w = TOWN_MW, h = TOWN_MH;
	std::vector<std::pair<int, int>> size{ { w, h } };
	while (w > 2 && h > 2) {
		const int W = (w + 1) / 2, H = (h + 1) / 2;
		std::vector<float> n((size_t)W * H * 4);
		const auto& q = pyr.back();
		for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int j = 0; j < 4; j++) n[((size_t)(y / 2) * W + x / 2) * 4 + j] += q[((size_t)y * w + x) * 4 + j];
		pyr.push_back(std::move(n)), size.push_back({ w = W, h = H });
	}
	std::vector<float> cur;
	for (size_t l = pyr.size(); l-- > 0;) {
		const auto [W, H] = size[l];
		std::vector<float> n((size_t)W * H * 3);
		for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
			const float* q = &pyr[l][((size_t)y * W + x) * 4];
			float a = std::min(q[3], 1.f), under[3] = {};
			if (!cur.empty()) {
				const auto [w2, h2] = size[l + 1];
				const float u = std::clamp((x + .5f) / 2 - .5f, 0.f, w2 - 1.f), v = std::clamp((y + .5f) / 2 - .5f, 0.f, h2 - 1.f);
				const int i = std::min((int)u, std::max(w2 - 2, 0)), j = std::min((int)v, std::max(h2 - 2, 0)), i1 = std::min(i + 1, w2 - 1), j1 = std::min(j + 1, h2 - 1);
				const float f = u - i, g = v - j;
				for (int k = 0; k < 3; k++) under[k] = (cur[((size_t)j * w2 + i) * 3 + k] * (1 - f) + cur[((size_t)j * w2 + i1) * 3 + k] * f) * (1 - g) + (cur[((size_t)j1 * w2 + i) * 3 + k] * (1 - f) + cur[((size_t)j1 * w2 + i1) * 3 + k] * f) * g;
			}
			for (int k = 0; k < 3; k++) n[((size_t)y * W + x) * 3 + k] = (q[3] > 0 ? q[k] / q[3] : 0) * a + under[k] * (1 - a);
		}
		cur.swap(n);
	}
	for (int i = 0; i < M; i++) L->sky[i] = pack({ { cur[(size_t)i * 3], cur[(size_t)i * 3 + 1], cur[(size_t)i * 3 + 2] } });
	return L;
}
float town_depth(uint16_t v) { return exp2f((v / 65535.f - .05f) / .9f * 5); } // (= TOWN_LIB)
static uint16_t depth_to(float d) { return (uint16_t)(std::clamp(log2f(d) / 5 * .9f + .05f, 0.f, 1.f) * 65535); }

// ---------------------------------------------------------------- the buildings
bool dark_town(int type) { return type == 3 || type == 5; } // painted by the light of its fires and windows
// How deep a building is: at its foot as the ground there (or what it stands on), leaning back a little above, round at its sides.
static std::shared_ptr<const std::vector<uint16_t>> shape_of(const TownLand& land, const TownPart& p, std::vector<float>& all) // all: of what is drawn so far
{
	const int w = p.w, h = p.h;
	const float fixed = p.far_;
	const auto& px = p.pic->px;
	auto solid = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && px[(size_t)y * w + x] >> 24 > 170; };
	std::vector<float> foot(w, -1e6f), z(w), z2(w);
	for (int x = 0; x < w; x++) for (int y = h - 1; y >= 0; y--) if (solid(x, y)) { foot[x] = (float)y + 1; break; }
	for (int x = 1; x < w; x++) foot[x] = std::max(foot[x], foot[x - 1] - .5f); // what hangs over belongs to the foot beside it
	for (int x = w - 2; x >= 0; x--) foot[x] = std::max(foot[x], foot[x + 1] - .5f);
	for (int x = 0; x < w; x++) {
		const int X = std::clamp(p.x + x, 0, TOWN_W - 1), Y = p.y + (int)foot[x] + 1;
		z[x] = fixed > 0 ? fixed : Y >= TOWN_H - 1 ? ground_at((float)std::min(Y, TOWN_H + 4)) : all[(size_t)std::clamp(Y, 0, TOWN_H - 1) * TOWN_W + X];
	}
	// Each piece of it stands in one place and turns away by 45 degrees at most, whatever hill or water its columns end on: else it would bend when the camera moves
	std::vector<int> piece(w, -1);
	int n_ = 0;
	for (int x = 0; x < w; x++) { bool any = false; for (int y = 0; y < h && !any; y++) any = solid(x, y); if (any) piece[x] = x && piece[x - 1] >= 0 ? piece[x - 1] : n_++; }
	if (n_ && fixed <= 0) {
		for (int x = 1; x < w; x++) if (piece[x] < 0) piece[x] = piece[x - 1], z[x] = z[x - 1]; else if (piece[x] == piece[x - 1]) z[x] = std::min(z[x], z[x - 1] * (1 + 1 / F));
		for (int x = w - 2; x >= 0; x--) if (piece[x] < 0) piece[x] = piece[x + 1], z[x] = z[x + 1]; else if (piece[x] == piece[x + 1]) z[x] = std::min(z[x], z[x + 1] * (1 + 1 / F));
	}
	for (int x = 0; x < w; x++) { float s = 0; int n = 0; for (int k = -7; k <= 7; k++) if (x + k >= 0 && x + k < w && piece[x + k] == piece[x]) s += z[x + k], n++; z2[x] = s / n; }
	std::vector<float> in((size_t)w * h); // how far to its outline (chamfer)
	for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
		float& v = in[(size_t)y * w + x];
		if (!solid(x, y)) { v = 0; continue; }
		const bool side = p.x + x <= 1 || p.x + x >= TOWN_W - 2;
		v = side ? 1e3f : 1.f;
		if (x) v = std::min(side ? 1e3f : 1e6f, in[(size_t)y * w + x - 1] + 1); else if (!side) v = 1;
		if (y) v = std::min(v, in[(size_t)(y - 1) * w + x] + 1);
	}
	for (int y = h - 1; y >= 0; y--) for (int x = w - 1; x >= 0; x--) {
		float& v = in[(size_t)y * w + x];
		if (x + 1 < w) v = std::min(v, in[(size_t)y * w + x + 1] + 1); else if (p.x + x < TOWN_W - 2) v = std::min(v, 1.f);
		if (y + 1 < h) v = std::min(v, in[(size_t)(y + 1) * w + x] + 1);
	}
	const float R = std::clamp(std::min(w, h) * .3f, 5.f, 34.f), thick = std::clamp(std::min(w, h) * .55f, 8.f, 90.f);
	auto o = std::make_shared<std::vector<uint16_t>>((size_t)w * h * 4);
	std::vector<uint8_t> lamp((size_t)w * h);
	light_up(land, p.id, w, h, lamp, nullptr);
	for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
		const size_t i = (size_t)y * w + x;
		const float up = std::max(foot[x] - y, 0.f), e = std::clamp(in[i] / R, 0.f, 1.f), round = 1 - sqrtf(1 - (1 - e) * (1 - e));
		const int X = p.x + x, Y = p.y + y;
		const float d = z2[x] * (1 + .10f * up / F + (fixed > 0 ? 0.f : round * std::min(up / R, 1.f) * R * .8f / F));
		(*o)[i * 4] = depth_to(d), (*o)[i * 4 + 1] = lamp[i] * 257, (*o)[i * 4 + 2] = (uint16_t)(thick / 128 * 65535);
		if (p.soft != 2 && px[i] >> 24 > 127 && X >= 0 && Y >= 0 && X < TOWN_W && Y < TOWN_H) all[(size_t)Y * TOWN_W + X] = d;
	}
	return o;
}
void town_shapes(Town& t)
{
	std::vector<float> all(TOWN_W * TOWN_H);
	for (int y = 0; y < TOWN_H; y++) for (int x = 0; x < TOWN_W; x++) all[(size_t)y * TOWN_W + x] = town_depth(*t.land, x + TOWN_X0, y + TOWN_Y0);
	for (TownPart& p : t.parts) p.deep = shape_of(*t.land, p, all);
}
void town_lamps(const TownLand& l, int id, int w, int h, std::vector<TownGlow>& glow) { std::vector<uint8_t> lamp; light_up(l, id, w, h, lamp, &glow); }
std::shared_ptr<MapData> town_around(int type, const TownLand& l, int rw, int rh)
{
	static uint32_t id = 0x40000000;
	auto m = std::make_shared<MapData>();
	m->id = ++id, m->w = m->h = 4, m->cell.assign(4 * 4 * 4, 0), m->avg = 0xff404040;
	Land& g = m->land[0];
	g.w = g.h = 17, g.z.assign(17 * 17, 0), g.sw = g.sh = 32, g.shore.assign(32 * 32, -100);
	memcpy(m->sky[0], l.up, 12), memcpy(m->sky[1], l.low, 12);
	static const int GROUND[TOWNS] = { T_GRASS, T_ROUGH, T_GRASS, T_GRASS, T_WASTE, T_ROUGH };
	m->ground = GROUND[type];
	static const struct { const char* low; uint32_t leaf, rock; } KIT[TOWNS] = { { "BBRBB", 0x4c6a2c, 0x76706a }, { "RBRRB", 0x6a7434, 0x9a8468 }, { "BBBRB", 0x3c7a24, 0x7a7a6a }, { "BRBBR", 0x5c7434, 0x6e6c62 }, { "RRCRB", 0x6d7434, 0xa05a34 }, { "RDRSR", 0x3a3430, 0x4a4650 } };
	static const struct { char c; int first, n; float wide, high; } K[] = { { 'P', M_PINE, 3, 58, 360 }, { 'D', M_DEAD, 2, 60, 250 }, { 'W', M_WILLOW, 2, 84, 280 }, { 'B', M_BUSH, 2, 36, 40 }, { 'R', M_ROCK, 3, 46, 40 }, { 'S', M_SPIKE, 2, 60, 210 }, { 'C', M_CACTUS, 1, 30, 150 }, { 'Y', M_CRYSTAL, 1, 24, 78 } };
	const auto& k = KIT[type];
	const TownView v = town_view(rw, rh);
	const float low = rh / v.s; // the lowest row in view
	int n = type * 1000;
	auto rnd = [&] { return hash(++n, 4711); };
	const float edge_ = PANEL_W / v.s / 2 + 4;
	for (int i = 0; i < 110; i++) { // below the painting, left and right of the interface: a row along its edge, then bigger ones before it
		const bool row1 = i < 60;
		const float row = row1 ? TOWN_H + 3 + 6 * rnd() : TOWN_H + 11 + (low - TOWN_H + 20) * sqrtf(rnd()), side = i & 1 ? 1.f : -1.f, x = MID + side * (row1 ? edge_ - 5 + (i / 2 + rnd()) * 7 : edge_ + 8 + 190 * rnd()), d = ground_at(row), near_ = ease((float)TOWN_H, low, row);
		const char c = row1 ? rnd() > .75f ? 'R' : k.low[(int)(rnd() * 1.99f)] : k.low[(int)(rnd() * .999f * strlen(k.low))];
		const auto* q = K;
		while (q->c != c) q++;
		if (const int X = (int)x + TOWN_X0, Y = (int)row + TOWN_Y0; X < 0 || X >= TOWN_MW || Y >= TOWN_MH || l.deep[((size_t)Y * TOWN_MW + X) * 4 + 2] > 9000) continue; // (a pond)
		const float high = (row1 ? 9 : 9 + 12 * near_) * (.7f + .6f * rnd()) * (strchr("PDWSC", c) ? 1.9f : 1.f), size = std::min(high / q->high, high * 1.6f / q->wide);
		float o[3];
		town_spot(v, x, row, d, o);
		bool room = true;
		for (const Plant& p : m->plants) if (hypotf(p.x - o[0], (p.y - o[1]) * 1.5f) < q->wide * size * .6f + (row1 ? 2 : 7)) room = false;
		if (!room) continue;
		const float a = .8f + .35f * rnd(), lay = c == 'Y' ? 0.f : .45f; // in the ground's own tone
		const uint32_t col = c == 'R' || c == 'S' ? k.rock : c == 'C' ? 0x547833 : c == 'Y' ? 0x4a78c8 : k.leaf;
		float t[3];
		for (int j = 0; j < 3; j++) t[j] = ((col >> (16 - 8 * j) & 255) / 255.f * .85f * (1 - lay) + l.ground[j] * 1.15f * lay) * a;
		m->plants.push_back({ o[0], o[1], -1, rnd() * 6.28f, t[0], t[1], t[2], size, q->first + std::min((int)(rnd() * q->n), q->n - 1) });
	}
	return m;
}

// The painting's pixel under a point of the window: of the nearest building that has one there, or of the painting itself
static bool unproject(const TownView& v, const Camera& c, float u, float w, float d, float& x, float& y) // of the things that deep
{
	x = MID + (u - .5f) * 2 * v.row * c.aspect, y = v.row + (w - .5f) * 2 * v.row;
	for (int i = 0; i < 4; i++) {
		float p[3], pu, pv, far_;
		town_spot(v, x, y, d, p);
		if (!camera_project(c, p[0], p[1], p[2], pu, pv, far_)) return false;
		x += (u - pu) * 2 * v.row * c.aspect, y += (w - pv) * 2 * v.row;
	}
	return true;
}
int town_pick(float u, float t, int& x, int& y)
{
	const auto w = scene_latest();
	if (!w || !w->town) return -2;
	const TownView v = town_view(w->rw, w->rh);
	const Camera c = hd_camera();
	float px = -20, py = -20;
	const auto& parts = w->town->parts;
	for (size_t i = parts.size(); i-- > 0;) {
		const TownPart& p = parts[i];
		if (p.soft == 2) continue;
		float d = town_depth((*p.deep)[((size_t)(p.h * 2 / 3) * p.w + p.w / 2) * 4]);
		for (int k = 0; k < 2; k++) { // its depth there
			if (!unproject(v, c, u, t, d, px, py)) break;
			const int X = (int)floorf(px) - p.x, Y = (int)floorf(py) - p.y;
			if (X < 0 || Y < 0 || X >= p.w || Y >= p.h) break;
			d = town_depth((*p.deep)[((size_t)Y * p.w + X) * 4]);
			if (k && p.pic->px[(size_t)Y * p.w + X] >> 24 > 60 && px < TOWN_W && py < TOWN_H) { x = (int)px, y = (int)py; return (int)i; }
		}
	}
	float d = 1.5f; // the ground or a hill
	for (int k = 0; k < 4; k++) { if (!unproject(v, c, u, t, d, px, py)) return -2; d = town_depth(*w->town->land, std::max((int)px + TOWN_X0, 0), std::max((int)py + TOWN_Y0, 0)); }
	if (px < 0 || py < 0 || px >= TOWN_W || py >= TOWN_H) return -2;
	x = (int)px, y = (int)py;
	return -1;
}
bool town_check() // at rest the camera sees the painting as painted
{
	for (int n = 0; n < 3; n++) {
		const int S[3][2] = { { 1770, 996 }, { 1024, 768 }, { 2560, 1080 } };
		World w;
		w.rw = S[n][0], w.rh = S[n][1];
		const TownView v = town_view(w.rw, w.rh);
		Camera c;
		c.fov = 2 * atanf(w.rh / 2.f / (F * v.s)), c.aspect = (float)w.rw / w.rh, c.dist = F * 1.3f, c.yaw = 0, c.pitch = asinf(v.sin), c.tx = MID, c.ty = -v.cos * c.dist, c.tz = v.eye - v.sin * c.dist;
		for (float d : { 1.f, 2.f, 7.f }) for (float x : { 0.f, 320.f, 630.f }) for (float y : { 5.f, 140.f, 250.f }) {
			float p[3], a, b, f, bx, by;
			town_spot(v, x, y, d, p);
			if (!camera_project(c, p[0], p[1], p[2], a, b, f) || fabsf(a * w.rw - (w.rw / 2.f + (x - MID) * v.s)) > .05f || fabsf(b * w.rh - y * v.s) > .05f || fabsf(f - F * d) > .1f) return false;
			if (!unproject(v, c, a, b, d, bx, by) || fabsf(bx - x) + fabsf(by - y) > .05f) return false;
			if (float q[3]; town_spot(v, x, y + 1, ground_at(y + 1), q), fabsf(q[2]) > .01f) return false; // the ground is level
		}
	}
	return fabsf(town_depth(depth_to(2.5f)) - 2.5f) < .001f;
}

std::string town_spots() // for the tests: of every building a point in the open: its id, the painting there, the window
{
	const auto w = scene_latest();
	std::string o;
	if (!w || !w->town) return o;
	const TownView v = town_view(w->rw, w->rh);
	const Camera c = hd_camera();
	std::vector<int> top(TOWN_W * TOWN_H, -1);
	const auto& parts = w->town->parts;
	for (size_t i = 0; i < parts.size(); i++) for (int y = 0; y < parts[i].h; y++) for (int x = 0; x < parts[i].w; x++)
		if (const int X = parts[i].x + x, Y = parts[i].y + y; X >= 0 && Y >= 0 && X < TOWN_W && Y < TOWN_H && parts[i].pic->px[(size_t)y * parts[i].w + x] >> 24 > 60) top[Y * TOWN_W + X] = (int)i;
	for (size_t i = 0; i < parts.size(); i++) {
		int best = 0, bx = 0, by = 0;
		for (int y = 5; y < TOWN_H - 5; y += 2) for (int x = 5; x < TOWN_W - 5; x += 2) {
			int n = 0;
			if (top[y * TOWN_W + x] == (int)i) for (int b = -5; b <= 5; b += 5) for (int a = -5; a <= 5; a += 5) n += top[(y + b) * TOWN_W + x + a] == (int)i;
			if (n > best) best = n, bx = x, by = y;
		}
		float q[3], a, b, f;
		if (!best) continue;
		town_spot(v, bx + .5f, by + .5f, town_depth((*parts[i].deep)[((size_t)(by - parts[i].y) * parts[i].w + bx - parts[i].x) * 4]), q);
		if (camera_project(c, q[0], q[1], q[2], a, b, f)) { char l[80]; sprintf(l, "%d %d %d %d %d %d,", parts[i].id, best, bx, by, (int)(a * w->rw), (int)(b * w->rh)); o += l; }
	}
	return o;
}

// ================================================================ the renderer's part
extern const char *TOWN_SCENE, *TOWN_GBUF, *TOWN_ENLARGE;
static const char* TOWN_LIB = R"(
const float FL = 686.0; // TOWN_F
uniform vec4 u_rest; // sine and cosine of the painter's pitch, his height, the painting's row at the middle of the view
vec3 spot(vec2 p, float d) { vec3 v = vec3(p.x - 320.0, u_rest.w - p.y, FL) * d; return vec3(320.0 + v.x, -v.y * u_rest.x - v.z * u_rest.y, u_rest.z + v.y * u_rest.y - v.z * u_rest.x); }
float deep(float v) { return exp2((v - 0.05) / 0.9 * 5.0); }
uniform vec4 u_at;   // its corner in the painting, its size
uniform vec4 u_from; // its corner in the texture, 1 / the texture's size
uniform vec4 u_how;  // what (0 ground, 1 sky, 2 a building, 3 it upside down), the grid's cell, its columns, the back of it
)";
static const char* TOWN_VS = R"(
uniform mat4 u_lmat;
out vec2 v_p;
out vec3 v_w;
out float v_cut; // the depth's number; for shadows: 1 at an edge
out float v_pull; // some of it was moved to the nearer side of an edge
void main()
{
	vec2 p = min(vec2(gl_VertexID >> 1, gl_InstanceID + (gl_VertexID & 1)) * u_how.y, u_at.zw), t = (p + u_from.xy) * u_from.zw;
	vec4 k = textureLod(u_deep, t, 0.0);
	float d = u_how.x > 0.5 && u_how.x < 1.5 ? 24.0 : deep(k.r);
	v_cut = k.r, v_pull = 0.0;
#ifdef SHADOW
	v_cut = 0.0;
#endif
	if (abs(u_how.x) < 0.5 && textureLod(u_falls, t, 0.0).b > 0.5) { // an edge: a tree before the hill behind it
		vec2 s = u_from.zw * 2.5;
		vec4 n = vec4(textureLod(u_deep, t + vec2(s.x, 0.0), 0.0).r, textureLod(u_deep, t - vec2(s.x, 0.0), 0.0).r, textureLod(u_deep, t + vec2(0.0, s.y), 0.0).r, textureLod(u_deep, t - vec2(0.0, s.y), 0.0).r);
		vec4 m = vec4(textureLod(u_deep, t + s, 0.0).r, textureLod(u_deep, t - s, 0.0).r, textureLod(u_deep, t + vec2(s.x, -s.y), 0.0).r, textureLod(u_deep, t + vec2(-s.x, s.y), 0.0).r);
		vec4 lo4 = min(n, m), hi4 = max(n, m);
		float lo = min(k.r, min(min(lo4.x, lo4.y), min(lo4.z, lo4.w))), hi = max(k.r, max(max(hi4.x, hi4.y), max(hi4.z, hi4.w)));
#ifdef SHADOW
		v_cut = step(0.021, hi - lo); // no curtain between the two
#else
		if (hi - lo > 0.018) d = deep(lo), v_cut = lo, v_pull = 1.0; // the nearer one goes on a little; its outline is cut out of that
#endif
	}
#ifdef SHADOW
	else d += u_how.w * k.b * 128.0 / FL;
#endif
	if (u_how.x < -0.5) d *= 1.0012; // (what's behind an edge: behind all of the rest)
	v_p = p;
	v_w = spot(p + u_at.xy, d);
	if (u_how.x > 2.5) v_w.z = -v_w.z;
#ifdef SHADOW
	gl_Position = clipLight(u_lmat * vec4(v_w, 1.0));
#else
	gl_Position = clip(toView(v_w));
#endif
}
)";
static const char* TOWN_FS = R"(
in vec2 v_p;
in vec3 v_w;
in float v_cut;
in float v_pull;
uniform vec4 u_look;  // night, relief, waves, how much lamps and fires shine
uniform vec4 u_state; // buildings: the texture's layer now, the one before, how far from that to this; just built: 0..1
uniform vec4 u_line;  // under the mouse
uniform vec3 u_sunw;
uniform float u_drift;
uniform float u_burn; // what's bright on it shines by itself
#ifdef PART
vec4 plain(vec2 t) { return textureLod(u_parts, vec3(t * u_from.zw, g_layer), 0.0); }
#else
vec4 plain(vec2 t) { return textureLod(u_art, t * u_from.zw, 0.0); }
#endif
vec3 bump(vec2 t, float mag) // from the depth: which way it faces; of two sides the one that doesn't jump
{
	vec2 s = u_from.zw * 1.6;
	float c = textureLod(u_deep, t * u_from.zw, 0.0).r, l = textureLod(u_deep, t * u_from.zw - vec2(s.x, 0.0), 0.0).r, r = textureLod(u_deep, t * u_from.zw + vec2(s.x, 0.0), 0.0).r, u = textureLod(u_deep, t * u_from.zw - vec2(0.0, s.y), 0.0).r, d = textureLod(u_deep, t * u_from.zw + vec2(0.0, s.y), 0.0).r;
	vec2 p = t - u_from.xy + u_at.xy;
	vec3 o = spot(p, deep(c));
	float gx = abs(r - c) < abs(c - l) ? r - c : c - l, gy = abs(d - c) < abs(c - u) ? d - c : c - u;
	vec3 x = spot(p + vec2(1.6, 0.0), deep(c + gx * step(abs(gx), 0.015))) - o, y = spot(p + vec2(0.0, 1.6), deep(c + gy * step(abs(gy), 0.015))) - o;
	return normalize(cross(x, y) + vec3(0.0, 1e-6, 1e-6)); // (rows go down)
}
float lum(vec3 c) { return dot(c, vec3(0.3, 0.6, 0.1)); }
// Someone is at home: the light comes through the painted panes; leads, frames and curtains stay dark before it
vec3 home(vec3 c, vec2 t, inout vec3 e)
{
#ifdef PART
	const int L = 1;
#else
	const int L = 3;
#endif
	vec2 at = t * u_from.zw;
	vec4 near4 = L == 1 ? textureGather(u_deep, at, 1) : textureGather(u_deep, at, 3);
	float own = max(max(near4.x, near4.y), max(near4.z, near4.w)), here = textureLod(u_deep, at, 0.0)[L], who = clamp(own * 2.0 - 1.0, 0.0, 1.0);
	float lamp = smoothstep(0.35, 0.65, here / max(own, 0.01)) * smoothstep(who * 0.7, who * 0.7 + 0.2, u_look.x) * (0.95 + 0.05 * sin(u_eye.w * (3.0 + who * 5.0) + who * 40.0));
	if (lamp <= 0.0) return c;
	float m = 0.0, n = 0.0, p = lum(c);
	for (int i = 0; i < 16; i++) { // how bright the whole window is painted
		float an = float(i) * 2.3999632;
		vec2 q = t + vec2(cos(an), sin(an)) * (0.8 + 0.32 * float(i));
		float w = step(own * 0.75, textureLod(u_deep, q * u_from.zw, 0.0)[L]);
		m += lum(plain(q).rgb) * w, n += w;
	}
	float all = m / max(n, 1.0), glass = smoothstep(0.08, 0.25, all), dark = mix(0.08, 0.03, glass); // (a dark hole is lit all over)
	float pane = clamp((p + dark) / (all + dark), 0.0, mix(1.0, 2.0, glass));
	pane *= sqrt(pane);
	lamp *= 1.0 - smoothstep(0.07, 0.18, c.r - c.b) * (1.0 - smoothstep(0.38, 0.52, p)); // (timber)
	vec3 warm = mix(vec3(1.0, 0.62, 0.24), vec3(1.0, 0.80, 0.48), who);
	e += warm * lamp * 0.55 * min(pane, 1.6) * u_look.w;
	return mix(c, warm * min(0.16 + 0.62 * pane, 1.25), clamp(lamp, 0.0, 1.0));
}
vec3 evening(vec3 c, float d) { return c * mix(vec3(1.0), vec3(1.42, 0.92, 0.72), u_look.x * smoothstep(1.8, 4.0, d) * smoothstep(0.0, 0.10, c.b - c.r)); } // the blue of the distance goes with the sky's
#ifdef SHADOW
void main()
{
	if (v_cut > 0.0) discard;
#ifdef PART
	g_layer = u_state.x;
	if (plain(v_p + u_from.xy).a < 0.5) discard;
#else
	if (textureLod(u_deep, (v_p + u_from.xy) * u_from.zw, 0.0).g > 0.5) discard;
#endif
}
#elif defined(PART)
void main()
{
	vec2 t = v_p + u_from.xy, edge_ = min(v_p, u_at.zw - v_p);
	float mag = max(length(dFdx(t)), length(dFdy(t)));
	g_dx = dFdx(t), g_dy = dFdy(t);
	g_layer = u_state.x;
	vec4 c = enlarge(t);
	if (u_state.z < 1.0) { g_layer = u_state.y; c = mix(enlarge(t), c, u_state.z); g_layer = u_state.x; }
	if (min(edge_.x, edge_.y) < -0.01) c = vec4(0.0);
	vec4 k = textureLod(u_deep, t * u_from.zw, 0.0);
	float age = u_state.w > 3.0 ? u_state.w - 4.0 : u_state.w; // (+ 4: some of it is smoke)
	if (u_state.w < 0.0) { // magic, a picture in the clouds
		if (c.a < 0.004) discard;
		vec3 q = c.rgb / max(c.a, 1e-3);
		float hi = max(q.r, max(q.g, q.b)), lo = min(q.r, min(q.g, q.b));
		if (u_how.x > 2.5) { o_color = vec4(q, c.a); o_albedo = o_normal = o_emit = o_depth = o_more = o_motion = vec4(0.0); return; }
		o_color = o_albedo = vec4(q, c.a), o_emit = vec4(q * smoothstep(0.35, 0.8, hi) * smoothstep(0.1, 0.5, hi - lo) * 0.8 * u_look.w, c.a), o_normal = o_depth = o_more = o_motion = vec4(0.0);
		return;
	}
	float a = clamp((c.a - 0.5) / clamp(mag * 0.9, 0.12, 1.0) + 0.5, 0.0, 1.0);
	vec4 so = textureGather(u_parts, vec3(t * u_from.zw, g_layer), 3);
	so = so * (1.0 - so) * 4.0;
	float fade = smoothstep(0.1, 0.5, max(max(so.x, so.y), max(so.z, so.w))); // ground that came with it: goes over into the painting's
	a = mix(a, c.a, fade);
	if (u_state.w > 3.0) a = c.a;
	if (u_how.x > 2.5) { // for the water
		float b = smoothstep(0.35, 0.65, c.a) * exp(min(v_w.z, 0.0) / 160.0);
		if (b < 0.004) discard;
		vec3 q = c.rgb / max(c.a, 1e-3);
		float hi = max(q.r, max(q.g, q.b)), lo = min(q.r, min(q.g, q.b));
		o_color = vec4(q * (1.0 + 3.0 * smoothstep(0.6, 0.85, hi) * smoothstep(0.25, 0.5, hi - lo) * u_look.w), b);
		o_albedo = o_normal = o_emit = o_depth = o_more = o_motion = vec4(0.0);
		return;
	}
	vec3 rgb = c.rgb / max(c.a, 1e-3), e = vec3(0.0);
	if (age < 1.0) { // just built: it comes up out of the ground, with sparks at its edge
		float up = 1.0 - v_p.y / u_at.w, n = vnoise(v_p * 0.22) * 0.7 + vnoise(v_p * 0.9) * 0.3, w = age * 1.35 - up - n * 0.3;
		a *= smoothstep(-0.01, 0.01, w);
		e += vec3(1.0, 0.72, 0.30) * 2.2 * exp(-max(w, 0.0) * 16.0) * (0.4 + 0.9 * n);
	}
	if (u_line.a > 0.0 && a < 0.996) {
		float near_ = 0.0, wide = 0.0;
		for (int i = 0; i < 16; i++) { float an = float(i) * 0.3926991; vec2 q = vec2(cos(an), sin(an)); near_ = max(near_, plain(t + q * 1.1).a), wide += plain(t + q * 3.2).a; }
		near_ = max(smoothstep(0.55, 0.95, near_), min(wide / 16.0, 1.0) * 0.5) * u_line.a;
		if (near_ > a) {
			if (near_ < 0.01) discard;
			vec3 q = mix(u_line.rgb, rgb, a);
			o_color = o_albedo = vec4(q, near_), o_normal = vec4(dirView(vec3(0.0, 0.7, 0.7)), step(0.5, near_)), o_emit = vec4(u_line.rgb * 0.9 * (1.0 - a), near_);
			o_depth = vec4(toView(v_w).z, 3.0, 0.0, step(0.5, near_)), o_more = vec4(20.0, 0.0, 0.0, step(0.5, near_)), o_motion = vec4(0.0, 0.0, 0.0, step(0.5, near_));
			return;
		}
	}
	if (a < 0.02) discard;
	vec2 g = vec2(0.0); // the picture's own relief: bulging at the outline, brighter is higher
	for (int i = 0; i < 8; i++) {
		float an = float(i) * 0.7853982;
		vec2 q = vec2(cos(an), sin(an));
		vec4 s = plain(t + q * 1.3), s2 = plain(t + q * 3.6);
		g += q * (s.a * 0.30 + s2.a * 0.40 + lum(s.rgb + rgb * (1.0 - s.a)) * 0.9 + lum(s2.rgb + rgb * (1.0 - s2.a)) * 0.5);
	}
	g *= 0.45 * u_look.y;
	vec3 n = normalize(bump(t, mag) * vec3(1.0, 1.0, 0.8) + vec3(-g.x, 0.0, g.y) * 0.9);
	float hi = max(rgb.r, max(rgb.g, rgb.b)), lo = min(rgb.r, min(rgb.g, rgb.b)), fire = smoothstep(0.62, 0.86, hi) * smoothstep(0.28, 0.5, hi - lo);
	e += rgb * fire * u_look.w * u_burn * (0.35 + 1.0 * u_look.x);
	if (k.g > 0.02 && u_look.x > 0.02) rgb = home(rgb, t, e);
	float s = step(0.5, a);
	o_color = o_albedo = vec4(rgb, a);
	o_normal = vec4(dirView(n), s);
	o_emit = vec4(e, a);
	o_depth = vec4(toView(v_w).z, 3.0, 0.0, s), o_more = vec4(14.0 + 0.5 * k.b * 128.0, 0.0, 0.0, s);
	o_motion = vec4(0.0, 0.0, 0.0, s);
}
#else
void main()
{
	vec2 t = v_p + u_from.xy;
	float time = u_eye.w;
	g_dx = dFdx(t), g_dy = dFdy(t);
	o_motion = vec4(0.0, 0.0, 0.0, 1.0);
	if (u_how.x > 0.5) { // the sky: the painted clouds drift and change
		const float L = 26.0;
		float f = u_drift / L, a = fract(f), b = fract(f + 0.5);
		vec2 way = vec2(1.0, 0.0), curl = vec2(vnoise(t * 0.012 + time * 0.008), vnoise(t * 0.012 + 40.0 - time * 0.006)) - 0.5;
#ifdef MOBILE
#define CLOUDS plain
#else
#define CLOUDS enlarge
#endif
		vec3 c = mix(CLOUDS(t - way * (a - 0.5) * L + curl * (a - 0.5) * 9.0).rgb, CLOUDS(t - way * (b - 0.5) * L + curl * (b - 0.5) * 9.0).rgb, abs(a * 2.0 - 1.0));
		o_color = o_albedo = vec4(c, 1.0), o_normal = vec4(0.0, 0.0, -1.0, 1.0), o_emit = vec4(0.0), o_depth = vec4(toView(v_w).z, 5.0, 0.0, 1.0), o_more = vec4(0.0, 0.0, 0.0, 1.0);
		return;
	}
	vec4 k = textureLod(u_deep, t * u_from.zw, 0.0);
	float a = 1.0 - k.g;
	if (u_how.x > -0.5 && v_pull > 0.0) {
		vec2 s = u_from.zw, q = t * u_from.zw;
		vec4 n = vec4(textureLod(u_deep, q + vec2(s.x, 0.0) * 2.5, 0.0).r, textureLod(u_deep, q - vec2(s.x, 0.0) * 2.5, 0.0).r, textureLod(u_deep, q + vec2(0.0, s.y) * 2.5, 0.0).r, textureLod(u_deep, q - vec2(0.0, s.y) * 2.5, 0.0).r);
		float lo = min(k.r, min(min(n.x, n.y), min(n.z, n.w))), hi = max(k.r, max(max(n.x, n.y), max(n.z, n.w)));
		if (hi - lo > 0.018 && abs(v_cut - lo) < 0.0025) {
			float own = 0.2 * (k.r + textureLod(u_deep, q + s * 0.8, 0.0).r + textureLod(u_deep, q - s * 0.8, 0.0).r + textureLod(u_deep, q + vec2(s.x, -s.y) * 0.8, 0.0).r + textureLod(u_deep, q + vec2(-s.x, s.y) * 0.8, 0.0).r);
			a *= 1.0 - smoothstep(0.15, 0.45, (own - lo) / (hi - lo));
		} else if (abs(k.r - v_cut) > 0.0025) discard; // stretched between the two
	}
	if (a < 0.02) discard;
	vec2 fl = textureLod(u_falls, t * u_from.zw, 0.0).rg * 2.55 - 1.28; // (128: still)
	fl *= step(0.03, dot(fl, fl));
	vec2 dx = dFdx(v_w.xy), dy = dFdy(v_w.xy);
	vec3 n = bump(t, 1.0), c, e = vec3(0.0);
	float relief = 0.0, sort_ = 1.0, wet = smoothstep(0.35, 0.65, k.b);
	vec4 alb = vec4(0.0);
	if (wet > 0.0) {
		vec2 slope;
		float var;
		vec3 chop;
		fftWaves(v_w.xy * 2.2, dx * 2.2, dy * 2.2, slope, var, chop);
		slope *= u_look.z * wet;
		c = enlarge(t + slope * vec2(5.0, 9.0)).rgb;
		c *= 1.0 + dot(slope, u_sunw.xy) * 0.5;
		if (wet > 0.5) {
			sort_ = 4.0, n = normalize(vec3(-slope * 0.8, 1.0));
			o_color = vec4(c, a), o_albedo = vec4(0.0, clamp(dot(slope, slope) * 1.5, 0.0, 1.0), sqrt(clamp(var * u_look.z * u_look.z / 0.25, 0.0, 1.0)), step(0.5, a));
			o_normal = vec4(dirView(n), step(0.5, a)), o_emit = vec4(0.0), o_depth = vec4(toView(v_w).z, sort_, 0.0, step(0.5, a)), o_more = vec4(0.0, 0.0, 0.0, step(0.5, a));
			return;
		}
	} else if (dot(fl, fl) > 0.0) { // falling water: the painting slides down along itself
		const float L = 13.0;
		float p = time * 2.6, f = fract(p), h = fract(p + 0.5), run = length(fl);
		vec2 way = fl / run * L;
		c = mix(enlarge(t - way * (f - 0.5)).rgb, enlarge(t - way * (h - 0.5)).rgb, abs(f * 2.0 - 1.0));
		float s = vnoise(vec2(dot(t, vec2(-fl.y, fl.x) / run) * 0.9, dot(t, fl / run) * 0.13 - time * 4.5)) * 0.6 + vnoise(vec2(dot(t, vec2(-fl.y, fl.x) / run) * 2.1, dot(t, fl / run) * 0.3 - time * 8.0)) * 0.4;
		c *= mix(1.0, 0.72 + 0.62 * s, smoothstep(0.35, 0.65, lum(c)) * min(run * 3.0, 1.0));
	} else c = evening(enlarge(t).rgb, deep(k.r));
	vec2 g = vec2(0.0);
	for (int i = 0; i < 8; i++) { float an = float(i) * 0.7853982; vec2 q = vec2(cos(an), sin(an)); g += q * (lum(plain(t + q * 1.3).rgb) + 0.5 * lum(plain(t + q * 3.4).rgb)); }
	g *= 0.45 * u_look.y;
	n = normalize(n + vec3(-g.x, 0.0, g.y) * 0.8 * (1.0 - wet));
	vec2 fine = vec2(v_w.x, v_w.y - v_w.z * 1.4); // finer than it was painted: grain that lies on it, gone where it would be smaller than a pixel
	float small = clamp(1.6 - 1.5 * length(fwidth(fine)), 0.0, 1.0) * (1.0 - wet) * u_lev.w;
	vec2 to = normalize(u_sunw.xy + 1e-4) * 0.35;
	float d = (vnoise(fine * 0.9) - 0.5) * 0.5 + (vnoise(fine * 2.3 + 9.0) - 0.5) * 0.5, d2 = (vnoise((fine + to) * 0.9) - 0.5) * 0.5 + (vnoise((fine + to) * 2.3 + 9.0) - 0.5) * 0.5;
	c *= 1.0 + d * 0.13 * small;
	relief = clamp((d - d2) * 0.10 * small, -0.10, 0.10);
	float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), fire = smoothstep(0.62, 0.86, hi) * smoothstep(0.35, 0.6, hi - lo) * u_burn;
	e = c * fire * u_look.w * (0.35 + u_look.x);
	if (k.a > 0.02 && u_look.x > 0.02) c = home(c, t, e);
	float s = step(0.5, a);
	o_color = o_albedo = vec4(c, a);
	o_normal = vec4(dirView(n), s);
	o_emit = vec4(e, a);
	o_depth = vec4(toView(v_w).z, sort_ + 0.8 * max(1.0 - a, 0.4 * smoothstep(5.5, 8.0, deep(k.r))), 0.0, s), o_more = vec4(relief, 0.0, 0.0, s); // (up to 1.4: fading into the sky, for the light; far hills belong to it)
	o_motion = vec4(0.0, 0.0, 0.0, s);
}
#endif
)";

extern const char* const TOWN_LIFE[2];
static GLuint life_program() { static GLuint p; if (!p) p = gl_program("town's air", { { GL_VERTEX_SHADER, std::string(TOWN_SCENE) + TOWN_LIB + TOWN_LIFE[0] }, { GL_FRAGMENT_SHADER, std::string(TOWN_SCENE) + TOWN_LIFE[1] } }); return p; }
static GLuint p_ground, p_part, p_ground_s, p_part_s, t_paint, t_paint2, t_sky, t_deep, t_deep2, t_flow, t_parts, t_shapes, t_tags[4]; // (tags: the filter's, of the painting, what's behind it, the sky, the buildings)
static int s_filter;
constexpr int ROOM = 2048;
struct Slot { int u = 0, v = 0, w = 0, h = 0, layer = 0; const TownPic* pic = nullptr; std::shared_ptr<const TownPic> hold; double t = -1e9; bool moves = false; double duration = .15; };
static std::vector<Slot> s_slots;
static std::vector<uint32_t> s_cols;  // the ground's colours, for the rays: a cell of 16 px each
uint32_t town_colour(int x, int y) { return s_cols[(size_t)y * (TOWN_MW / 16) + x]; }
static uint32_t s_up_id, s_up_set;
static const TownLand* s_up_land;

static GLenum fine() { return !g_es || gl_extension("GL_EXT_texture_norm16") ? GL_RGBA16 : GL_RGBA16F; }
static void upload_fine(GLuint t, int x, int y, int w, int h, const uint16_t* p)
{
	if (fine() == GL_RGBA16) { glTextureSubImage2D(t, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_SHORT, p); return; }
	std::vector<float> f((size_t)w * h * 4);
	for (size_t i = 0; i < f.size(); i++) f[i] = p[i] / 65535.f;
	glTextureSubImage2D(t, 0, x, y, w, h, GL_RGBA, GL_FLOAT, f.data());
}
static GLuint texture2d(GLenum f, int w, int h, int layers = 0)
{
	const GLuint t = gl_texture(layers ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D, f, w, h, std::max(layers, 1));
	glTextureParameteri(t, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTextureParameteri(t, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTextureParameteri(t, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTextureParameteri(t, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	return t;
}
static void programs()
{
	const std::string scene = TOWN_SCENE, dark = std::string("#version 460 core\n#define SHADOW\n") + (TOWN_SCENE + 18);
	const std::string both = std::string("layout(binding = 4) uniform sampler2D u_deep;\nlayout(binding = 5) uniform sampler2D u_falls; // (.b: an edge is near)\n") + TOWN_LIB;
	const std::string filter = s_filter ? "#define FILTER " + std::to_string(s_filter) + "\n" + (art_tagged(s_filter) ? ART_FILTER : "") : ""; // (in the shader and unused, it would cost a sixth of the frames)
	const std::string ground = both + "uniform vec4 u_lev;\nlayout(binding = 1) uniform sampler2D u_art;\n#define ART(p) texelFetch(u_art, clamp(p, ivec2(0), textureSize(u_art, 0) - 1), 0)\nlayout(binding = 12) uniform sampler2D u_tags;\n#define TAG(p) texelFetch(u_tags, clamp(p, ivec2(0), textureSize(u_tags, 0) - 1), 0)\n" + filter + TOWN_ENLARGE + FFT_WAVES_GLSL;
	const std::string part = both + "#define PART\nuniform vec4 u_lev;\nlayout(binding = 8) uniform sampler2DArray u_parts;\nfloat g_layer = 0.0;\n#define ART(p) texelFetch(u_parts, ivec3(p, int(g_layer + 0.5)), 0)\nlayout(binding = 13) uniform sampler2DArray u_ptags;\n#define TAG(p) texelFetch(u_ptags, ivec3(p, int(g_layer + 0.5)), 0)\n" + filter + TOWN_ENLARGE;
	p_ground = gl_program("town", { { GL_VERTEX_SHADER, scene + both + TOWN_VS }, { GL_FRAGMENT_SHADER, scene + TOWN_GBUF + ground + TOWN_FS } });
	p_part = gl_program("town's buildings", { { GL_VERTEX_SHADER, scene + both + TOWN_VS }, { GL_FRAGMENT_SHADER, scene + TOWN_GBUF + part + TOWN_FS } });
	p_ground_s = gl_program("town shadow", { { GL_VERTEX_SHADER, dark + both + TOWN_VS }, { GL_FRAGMENT_SHADER, dark + ground + TOWN_FS } });
	p_part_s = gl_program("town's buildings' shadow", { { GL_VERTEX_SHADER, dark + both + TOWN_VS }, { GL_FRAGMENT_SHADER, dark + part + TOWN_FS } });
}
static void drop_programs() { for (GLuint* p : { &p_ground, &p_part, &p_ground_s, &p_part_s }) glDeleteProgram(*p), *p = 0; }
void town_shaders(int filter) { s_filter = filter, drop_programs(), programs(), life_program(); }
GLuint town_program(int what) {
	if (what == TOWN_AIR) return life_program();
	 if (!p_ground) programs(); return what == TOWN_PARTS || what == TOWN_MIRROR ? p_part : what == TOWN_GROUND_SHADOW ? p_ground_s : what == TOWN_PARTS_SHADOW ? p_part_s : p_ground; }

void town_upload(const World& f, double t)
{
	const Town& o = *f.town;
	if (!t_paint) {
		t_paint = texture2d(GL_RGBA8, TOWN_MW, TOWN_MH), t_paint2 = texture2d(GL_RGBA8, TOWN_MW, TOWN_MH), t_deep2 = texture2d(fine(), TOWN_MW, TOWN_MH), t_sky = texture2d(GL_RGBA8, TOWN_MW, TOWN_MH), t_deep = texture2d(fine(), TOWN_MW, TOWN_MH), t_flow = texture2d(GL_RGBA8, TOWN_MW, TOWN_MH);
		t_parts = texture2d(GL_RGBA8, ROOM, ROOM, 2), t_shapes = texture2d(fine(), ROOM, ROOM);
	}
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	if (s_filter != cfg.town_filter) s_filter = cfg.town_filter, s_up_land = nullptr, s_up_set = 0, drop_programs(); // all of it again
	if (art_tagged(s_filter) && !t_tags[0]) for (int i = 0; i < 4; i++) t_tags[i] = i < 3 ? texture2d(GL_RGBA8, TOWN_MW, TOWN_MH) : texture2d(GL_RGBA8, ROOM, ROOM, 2);
	if (s_up_land != o.land.get()) {
		const TownLand& l = *(s_up_land = o.land.get());
		glTextureSubImage2D(t_paint, 0, 0, 0, TOWN_MW, TOWN_MH, GL_RGBA, GL_UNSIGNED_BYTE, l.paint.data()), glTextureSubImage2D(t_sky, 0, 0, 0, TOWN_MW, TOWN_MH, GL_RGBA, GL_UNSIGNED_BYTE, l.sky.data());
		upload_fine(t_deep, 0, 0, TOWN_MW, TOWN_MH, l.deep.data()), glTextureSubImage2D(t_flow, 0, 0, 0, TOWN_MW, TOWN_MH, GL_RGBA, GL_UNSIGNED_BYTE, l.flow.data());
		glTextureSubImage2D(t_paint2, 0, 0, 0, TOWN_MW, TOWN_MH, GL_RGBA, GL_UNSIGNED_BYTE, l.paint2.data()), upload_fine(t_deep2, 0, 0, TOWN_MW, TOWN_MH, l.deep2.data());
		const GLuint pics[3] = { t_paint, t_paint2, t_sky };
		if (art_tagged(s_filter)) for (int i = 0; i < 3; i++) art_filter(s_filter, pics[i], -1, 0, 0, TOWN_MW, TOWN_MH, t_tags[i]);
		s_cols.assign((TOWN_MW / 16) * (TOWN_MH / 16), 0);
		for (int y = 0; y < TOWN_MH / 16; y++) for (int x = 0; x < TOWN_MW / 16; x++) {
			C3 s = {};
			for (int k = 0; k < 64; k++) { const C3 q = rgb(l.paint[(size_t)(y * 16 + k / 8 * 2) * TOWN_MW + x * 16 + k % 8 * 2]); for (int j = 0; j < 3; j++) s.c[j] += q.c[j] / 64; }
			s_cols[(size_t)y * (TOWN_MW / 16) + x] = pack(s);
		}
	}
	if (s_up_id != o.id) s_up_id = o.id, s_open = t, s_up_set = 0;
	if (s_up_set != o.set || s_slots.size() != o.parts.size()) { // other buildings: a new place for each
		s_up_set = o.set;
		std::vector<int> by(o.parts.size());
		for (size_t i = 0; i < by.size(); i++) by[i] = (int)i;
		std::sort(by.begin(), by.end(), [&](int a, int b) { return o.parts[a].h > o.parts[b].h; });
		s_slots.assign(o.parts.size(), Slot());
		int x = 2, y = 2, row = 0;
		for (int i : by) {
			const TownPart& p = o.parts[i];
			if (x + p.w + 2 > ROOM) x = 2, y += row + 4, row = 0;
			if (y + p.h + 2 > ROOM) { LOGONCE("town: no room for building %d", p.id); continue; }
			Slot& s = s_slots[i];
			s.u = x, s.v = y, s.w = p.w, s.h = p.h, x += p.w + 4, row = std::max(row, p.h);
			// (a border: the filter looks a pixel beyond)
			static std::vector<uint32_t> none;
			none.assign((size_t)(p.w + 4) * (p.h + 4), 0);
			for (int l = 0; l < 2; l++) glTextureSubImage3D(t_parts, 0, s.u - 2, s.v - 2, l, p.w + 4, p.h + 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, none.data());
			static std::vector<uint16_t> wide;
			wide.resize((size_t)(p.w + 4) * (p.h + 4) * 4);
			for (int b = 0; b < p.h + 4; b++) for (int a = 0; a < p.w + 4; a++) memcpy(&wide[((size_t)b * (p.w + 4) + a) * 4], &(*p.deep)[((size_t)std::clamp(b - 2, 0, p.h - 1) * p.w + std::clamp(a - 2, 0, p.w - 1)) * 4], 8);
			upload_fine(t_shapes, s.u - 2, s.v - 2, p.w + 4, p.h + 4, wide.data());
		}
	}
	for (size_t i = 0; i < o.parts.size(); i++) {
		const TownPart& p = o.parts[i];
		Slot& s = s_slots[i];
		if (!s.w || s.pic == p.pic.get()) continue;
		s.duration = std::clamp(t - s.t, .016, .15);
		s.moves = s.pic != nullptr, s.layer ^= 1, s.t = t, s.pic = p.pic.get(), s.hold = p.pic;
		glTextureSubImage3D(t_parts, 0, s.u, s.v, s.layer, p.w, p.h, 1, GL_RGBA, GL_UNSIGNED_BYTE, p.pic->px.data());
		if (art_tagged(s_filter)) art_filter(s_filter, t_parts, s.layer, s.u - 2, s.v - 2, p.w + 4, p.h + 4, t_tags[3]);
	}
}
void town_draw(const World& f, int what, const TownLight& L, double t) // its program is bound, with the camera's uniforms
{
	const Town& o = *f.town;
	const GLuint p = town_program(what);
	const TownView v = town_view(f.rw, f.rh);
	glUniform4f(glGetUniformLocation(p, "u_rest"), v.sin, v.cos, v.eye, v.row);
	glUniform4f(glGetUniformLocation(p, "u_look"), L.night, cfg.relief, cfg.wave_height * .55f, cfg.lights > 0 ? 1.f : 0.f), glUniform3f(glGetUniformLocation(p, "u_sunw"), L.sun[0], L.sun[1], L.sun[2]);
	glUniform1f(glGetUniformLocation(p, "u_drift"), (float)fmod(t * 2.2 * cfg.cloud_speed, 26. * 4096));
	const GLint at_ = glGetUniformLocation(p, "u_at"), from = glGetUniformLocation(p, "u_from"), how = glGetUniformLocation(p, "u_how"), state = glGetUniformLocation(p, "u_state"), line = glGetUniformLocation(p, "u_line"), burn = glGetUniformLocation(p, "u_burn");
	glUniform1f(burn, dark_town(o.type));
	auto grid = [&](int w, int h, float cell, float kind, float back) {
		const int c = (int)ceilf(w / cell), r = (int)ceilf(h / cell);
		glUniform4f(how, kind, cell, (float)c, back);
		glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 2 * (c + 1), r);
	};
	if (what == TOWN_SKY || what == TOWN_GROUND || what == TOWN_GROUND_SHADOW) {
		glBindTextureUnit(1, what == TOWN_SKY ? t_sky : t_paint), glBindTextureUnit(12, t_tags[what == TOWN_SKY ? 2 : 0]), glBindTextureUnit(4, t_deep), glBindTextureUnit(5, t_flow);
		if (what != TOWN_GROUND_SHADOW) fft_waves_bind(p, 9);
		glUniform4f(at_, -TOWN_X0, -TOWN_Y0, TOWN_MW, TOWN_MH), glUniform4f(from, 0, 0, 1.f / TOWN_MW, 1.f / TOWN_MH);
		if (what == TOWN_SKY) grid(TOWN_MW, TOWN_MH, 64, 1, 0);
		else {
			if (what == TOWN_GROUND) { // under it all the ground in one piece, stretched at its edges: what shows through any crack
				const float none = 0;
				grid(TOWN_MW, TOWN_MH, 2, -2, 0), glClearBufferfv(GL_DEPTH, 0, &none);
			}
			if (what == TOWN_GROUND) glBindTextureUnit(1, t_paint2), glBindTextureUnit(12, t_tags[1]), glBindTextureUnit(4, t_deep2), grid(TOWN_MW, TOWN_MH, 2, -1, 0), glBindTextureUnit(1, t_paint), glBindTextureUnit(12, t_tags[0]), glBindTextureUnit(4, t_deep);
			grid(TOWN_MW, TOWN_MH, 2, 0, 0);
		}
		return;
	}
	glBindTextureUnit(8, t_parts), glBindTextureUnit(13, t_tags[3]), glBindTextureUnit(4, t_shapes);
	for (size_t i = 0; i < o.parts.size() && i < s_slots.size(); i++) {
		const TownPart& q = o.parts[i];
		const Slot& s = s_slots[i];
		if (!s.w || (q.soft == 2 && what == TOWN_PARTS_SHADOW)) continue;
		glUniform1f(burn, q.burns);
		const float age = q.since ? (float)std::clamp((now() - q.since) / 1.6, 0., 1.) : 1.f;
		const float phase = s.moves && (cfg.smooth || cfg.animation_interp) ? (float)std::clamp((t - s.t) / (cfg.animation_interp ? s.duration : .15), 0., 1.) : 1.f; // (one picture into the next)
		glUniform4f(state, (float)s.layer, (float)(s.layer ^ 1), phase, q.soft == 2 ? -1.f : age + q.soft * 4);
		glUniform4f(line, 1.f, .86f, .45f, q.over ? 1.f : 0.f);
		glUniform4f(from, (float)s.u, (float)s.v, 1.f / ROOM, 1.f / ROOM);
		glUniform4f(at_, (float)q.x, (float)q.y, (float)q.w, (float)q.h);
		if (what == TOWN_PARTS_SHADOW) grid(q.w, q.h, 4, 2, 0), grid(q.w, q.h, 4, 2, 1);
		else grid(q.w, q.h, g_mobile ? 5 : 3, what == TOWN_MIRROR ? 3.f : 2.f, 0);
	}
}

// ---------------------------------------------------------------- what moves in the air: no state, all from the time
static const char* LIFE_VS = R"(
uniform vec4 u_life;     // kind, how many, how much, the wind
uniform vec4 u_src[24];  // where smoke comes from, its size (below 0: a waterfall's spray)
uniform vec4 u_lit;      // the light in all, how dark
uniform vec3 u_sunl, u_air;
out vec2 v_c;
out vec4 v_col;
out vec3 v_more; // seed, my depth, how soft it meets things
vec3 h3(float n) { return fract(sin(vec3(n, n + 17.3, n + 41.9) * vec3(12.9898, 78.233, 37.719)) * 43758.5453); }
void main()
{
	float i = float(gl_InstanceID), t = u_eye.w, wind = u_life.w;
	int kind = int(u_life.x + 0.5);
	vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0, q = c;
	vec3 h = h3(i + 3.0), g = h3(i * 1.7 + 101.0), p = vec3(0.0);
	float size = 1.0, a = 1.0, soft = 5.0, turn = 0.0;
	vec3 col = vec3(1.0), day = u_sunl * u_lit.x;
	if (kind == 0) { // smoke, spray
		vec4 s = u_src[int(i) / 18];
		float k = mod(i, 18.0) / 18.0, e = floor(i / 18.0);
		if (s.w > 0.0) {
			float age = fract(t * 0.075 + k + h3(e).x), rise = 1.0 - (1.0 - age) * (1.0 - age);
			p = s.xyz + vec3(wind * 46.0 * age * age + 5.0 * age * sin(t * 0.5 + e * 2.0 + age * 5.0), 0.0, 62.0 * rise) * s.w;
			size = s.w * (2.6 + 11.5 * age), a = smoothstep(0.0, 0.10, age) * pow(1.0 - age, 1.4) * 0.42 * u_life.z;
			col = mix(vec3(0.62, 0.60, 0.60), vec3(0.88, 0.88, 0.90), age) * (0.25 * u_air + 0.75) * (0.25 + 0.75 * day);
			soft = 10.0 * s.w;
		} else {
			float age = fract(t * 0.42 + k + h.x);
			p = s.xyz + vec3((h.y - 0.5) * 20.0 * (0.4 + age), 0.0, 12.0 * h.z * age * (2.0 - age)) * -s.w;
			size = -s.w * (3.0 + 6.5 * age), a = smoothstep(0.0, 0.2, age) * (1.0 - age) * 0.20 * u_life.z;
			col = vec3(0.86, 0.93, 1.0) * day, soft = 14.0;
		}
		turn = h.y * 6.28 + t * (h.z - 0.5) * 0.3;
	} else if (kind <= 4) { // in all of the air: snow, embers, dust in the sun, leaves
		float d = mix(0.72, 4.2, h.z * h.z), fall = kind == 1 ? 27.0 : kind == 2 ? -21.0 : kind == 3 ? -1.6 : 15.0;
		vec2 at_ = vec2(fract(h.x + t * wind * (kind == 3 ? 5.0 : 14.0) / d / 740.0) * 740.0 - 50.0, fract(h.y + t * fall * (0.7 + 0.6 * g.x) / d / 380.0) * 380.0 - 10.0);
		at_ += vec2(sin(t * (0.6 + g.y) + i) * (kind == 4 ? 14.0 : 6.0), cos(t * (0.4 + g.z) + i * 2.0) * 3.0) / d;
		p = spot(at_, d);
		if (p.z < 0.0) a = 0.0;
		if (kind == 1) size = 0.9 + 1.1 * g.y, a *= 0.85 * u_life.z, col = vec3(0.96, 0.98, 1.0) * (0.2 + 0.85 * day);
		else if (kind == 2) { float up = at_.y / 380.0, f = 0.5 + 0.5 * sin(t * (5.0 + 7.0 * g.y) + i); size = 0.9 + 1.0 * g.y, a *= smoothstep(0.02, 0.5, up) * (0.45 + 0.55 * f) * u_life.z, col = mix(vec3(1.0, 0.20, 0.03), vec3(1.0, 0.62, 0.18), g.z) * 3.4; }
		else if (kind == 3) size = 0.55 + 0.9 * g.y, a *= (0.10 + 0.42 * pow(0.5 + 0.5 * sin(t * (0.5 + g.x) + i), 3.0)) * u_life.z, col = mix(vec3(1.0, 0.93, 0.74), u_air * 1.4, 0.3) * (0.25 + day);
		else { size = 1.7 + 1.0 * g.y, turn = t * (0.7 + g.x) + i, q.y *= 0.35 + 0.65 * abs(sin(t * (1.1 + g.y) + i * 1.3)), a *= min(u_life.z, 1.0), col = mix(vec3(0.42, 0.52, 0.12), vec3(0.72, 0.45, 0.10), g.z) * (0.15 + day); }
	} else if (kind == 5) { // fireflies, over the ground
		float d = mix(0.92, 2.6, h.z);
		p = spot(vec2(320.0 + (h.x - 0.5) * 690.0, 393.0 / d - 137.0), d);
		p.z = 5.0 + 32.0 * h.y + 7.0 * sin(t * (0.5 + 0.5 * g.x) + i), p.xy += vec2(sin(t * (0.3 + 0.4 * g.y) + i * 1.7), cos(t * 0.37 + i)) * 22.0;
		size = 2.3 + 1.2 * g.x, a = pow(max(sin(t * (0.5 + 0.7 * g.z) + i * 2.4), 0.0), 3.0) * u_life.z, col = vec3(0.72, 1.0, 0.25) * 2.2;
	} else if (kind == 6) { // birds, in flocks of 9 far off
		float f = floor(i / 9.0), n = mod(i, 9.0), k = fract(t / 95.0 + f * 0.43 + 0.12), side = mod(f, 2.0) < 0.5 ? 1.0 : -1.0, d = 6.0 + f * 1.5;
		vec2 at_ = vec2(320.0 + side * (k - 0.5) * 900.0 - side * abs(n - 4.0) * 5.6 - h.x * 5.0, 30.0 + f * 13.0 + (n - 4.0) * 3.0 + h.y * 4.0 + 9.0 * sin(k * 9.0 + f) + 1.2 * sin(t * 0.9 + i));
		p = spot(at_, d), size = 2.7 * d * (0.85 + 0.3 * h.z), col = mix(vec3(0.09, 0.09, 0.11), u_air, 0.22) * (0.2 + 0.8 * u_lit.x), a = min(u_life.z, 1.0) * smoothstep(0.0, 0.04, k) * smoothstep(1.0, 0.96, k), soft = 1.0;
	} else if (kind == 7) { // bats, to and fro
		float d = 1.8 + 2.6 * h.z, w = t * (0.33 + 0.25 * g.x) + i * 5.1;
		vec2 at_ = vec2(320.0 + 264.0 * sin(w * 0.61 + h.x * 6.0) + 48.0 * sin(w * 2.3), 58.0 + 40.0 * h.y + 24.0 * sin(w * 1.7 + 1.0) + 6.0 * sin(w * 5.1));
		p = spot(at_, d), size = 2.9 * d, col = vec3(0.035, 0.03, 0.04) + 0.06 * u_air, a = min(u_life.z, 1.0), soft = 1.0;
	} else { // mist, low and slow
		float d = mix(1.15, 4.6, h.z), wide = 1000.0 * d;
		p = spot(vec2(320.0, 393.0 / d - 137.0), d);
		p.x = 320.0 + (fract(h.x + t * (0.0016 + 0.0016 * g.x) * (0.3 + abs(wind))) - 0.5) * wide, p.z = 9.0 * d;
		float k = abs(p.x - 320.0) / (0.5 * wide);
		size = (50.0 + 48.0 * h.y) * sqrt(d), q.y *= 0.36, a = 0.23 * u_life.z * smoothstep(1.0, 0.7, k) * (0.65 + 0.35 * sin(t * 0.13 + i)), col = u_air * (0.12 + 0.95 * u_lit.x), soft = 48.0 * d;
	}
	float s = sin(turn), k = cos(turn);
	if (turn != 0.0) q = vec2(q.x * k - q.y * s, q.x * s + q.y * k);
	vec3 v = toView(p);
	v_more = vec3(i, v.z, soft), v_c = c, v_col = vec4(col, a);
	v.xy += q * size;
	gl_Position = clip(v);
	if (a <= 0.002) gl_Position = vec4(0.0);
}
)";
static const char* LIFE_FS = R"(
in vec2 v_c;
in vec4 v_col;
in vec3 v_more;
uniform vec4 u_life, u_lit;
uniform vec3 u_side; // where the sun is, on the screen
layout(binding = 0) uniform sampler2D u_depth;
out vec4 o;
void main()
{
	int kind = int(u_life.x + 0.5);
	float r = length(v_c), a = 0.0, z = texelFetch(u_depth, ivec2(gl_FragCoord.xy), 0).r, t = u_eye.w;
	vec3 c = v_col.rgb;
	if (kind == 0) {
		float n = fbm(v_c * 1.3 + v_more.x * 7.1 + vec2(0.0, t * 0.10));
		a = smoothstep(1.0, 0.15, r + (n - 0.5) * 1.1);
		c *= 0.80 + 0.32 * dot(v_c, u_side.xy) + 0.35 * (n - 0.5);
	} else if (kind == 8) {
		float n = fbm(v_c * vec2(2.6, 1.3) + v_more.x * 3.7 + vec2(t * 0.03, -t * 0.012));
		a = smoothstep(1.0, 0.0, r) * smoothstep(0.30, 0.75, n + 0.12);
	} else if (kind == 6 || kind == 7) {
		float s = v_more.x, beat = sin(t * (kind == 6 ? 7.0 + fract(s * 0.37) * 2.0 : 17.0) + s * 1.9) * (kind == 6 ? 0.35 + 0.65 * step(0.0, sin(t * 0.7 + s)) : 1.0), x = abs(v_c.x), y = v_c.y;
		float wing = x * 0.55 * beat - x * x * 0.25 * beat, w = (kind == 6 ? 0.16 : 0.30) * (1.0 - x) + 0.02;
		if (kind == 7) w *= 0.75 + 0.25 * abs(sin(x * 11.0));
		a = max(smoothstep(w + fwidth(y), w, abs(y - wing)) * step(x, 0.98), smoothstep(0.20, 0.12, length(v_c * vec2(1.0, 0.9) - vec2(0.0, -0.02))));
	} else if (kind == 4) a = smoothstep(1.0, 0.75, abs(v_c.y) + v_c.x * v_c.x * 0.95);
	else a = kind == 2 || kind == 5 ? exp(-5.0 * r * r) * smoothstep(1.0, 0.7, r) + (kind == 5 ? 0.35 * exp(-2.2 * r * r) * smoothstep(1.0, 0.6, r) : 0.0) : smoothstep(1.0, 0.3, r);
	a *= v_col.a;
	if (z > 0.0) a *= smoothstep(0.0, v_more.z, z - v_more.y);
	if (a < 0.002) discard;
	o = vec4(c * a, kind == 2 || kind == 5 ? 0.0 : a);
}
)";
extern const char* const TOWN_LIFE[2] = { LIFE_VS, LIFE_FS };
struct Air { int snow, embers, dust, leaves, flies, birds, bats, mist; float wind, thick; };
static const Air AIR[TOWNS] = { { 0, 0, 110, 10, 0, 18, 0, 0, .8f, 0 }, { 0, 0, 180, 0, 0, 9, 0, 0, 1.3f, 0 }, { 0, 0, 60, 34, 40, 9, 0, 14, .4f, .6f }, { 0, 0, 0, 0, 24, 0, 6, 24, .6f, .7f }, { 0, 0, 180, 0, 0, 9, 0, 0, 1.4f, 0 }, { 0, 20, 0, 0, 0, 0, 14, 24, .4f, .6f } };
struct Stack { int type; float x, y, size; bool built; }; // smoke comes from there, where a building is, or none; size below 0: a waterfall ends there
static const Stack STACKS[] = { { 0, 333, 163, .7f, true } };
void town_life(const World& f, GLuint depth, const TownLight& l, float time) // its target is bound, with GL_ONE, GL_ONE_MINUS_SRC_ALPHA
{
	const Town& o = *f.town;
	const GLuint p = life_program();
	const TownView v = town_view(f.rw, f.rh);
	const Air& a = AIR[o.type];
	auto at_ = [&](const char* n) { return glGetUniformLocation(p, n); };
	glUniform4f(at_("u_rest"), v.sin, v.cos, v.eye, v.row), glUniform4f(at_("u_lit"), l.day, l.night, 0, 0), glUniform3f(at_("u_sunl"), l.col[0], l.col[1], l.col[2]), glUniform3f(at_("u_air"), l.air[0], l.air[1], l.air[2]);
	glUniform3f(at_("u_side"), l.sun[0], l.sun[2], 0);
	glBindTextureUnit(0, depth);
	float src[24][4];
	int n = 0;
	for (const Stack& s : STACKS) if (s.type == o.type && n < 24) {
		float d = town_depth(*o.land, (int)s.x + TOWN_X0, (int)s.y + 4 + TOWN_Y0);
		bool built = false;
		for (const TownPart& q : o.parts) if (const int x = (int)s.x - q.x, y = (int)s.y + 4 - q.y; x >= 0 && y >= 0 && x < q.w && y < q.h && q.soft != 2 && q.pic->px[(size_t)y * q.w + x] >> 24 > 127) built = true, d = town_depth((*q.deep)[((size_t)y * q.w + x) * 4]);
		if (built != s.built) continue;
		town_spot(v, s.x, s.y, d * (s.size < 0 ? .97f : 1), src[n]), src[n++][3] = s.size * d;
	}
	auto draw = [&](int kind, float many, float much) { if (many >= 1 && much > 0) glUniform4f(at_("u_life"), (float)kind, many, much, a.wind), glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (int)many); };
	const float k = std::clamp(cfg.town_life, 0.f, 2.f);
	draw(8, a.mist * 1.f, a.thick * cfg.town_smoke);
	if (n) glUniform4fv(at_("u_src"), n, src[0]), draw(0, n * 18.f, cfg.town_smoke);
	draw(6, k > 0 ? a.birds * 1.f : 0, 1 - l.night), draw(7, a.bats * std::min(k, 1.5f), 1);
	draw(3, a.dust * k, 1 - .8f * l.night), draw(4, a.leaves * k, 1), draw(1, a.snow * k, 1), draw(2, a.embers * k, 1);
	draw(5, a.flies * k, dark_town(o.type) ? .55f + .45f * l.night : l.night);
}
}
