// The land of a battle: the game's picture of the field, our own hills, woods, torches and water around it; how deep the
// pictures on it are; which hex the mouse means. Its coordinates: the picture's pixels, 640 x 443, the ground seen from
// straight above. What is on it: src/fheroes2/hd2d/hd2d_battle.cpp.
#include "scene.h"
#include "config.h"
#include "host.h"
#include <cmath>
#include <SDL_events.h>
#include <SDL_timer.h>
namespace hd {

constexpr int OX = 1392, OY = 1500; // the field's place in our land of 112 x 80 tiles

int thing_shape(int w, int h, int below, int foot, int kind, const std::function<bool(int, int)>& pixel) // pixel: solid there, from its lower left; below: what it has under it; foot: over that lower edge
{
	Shape s;
	const int H = h + below;
	s.w = w, s.h = H, s.foot = (uint16_t)std::max(foot, 0);
	const float cw = w / (float)SHAPE, ch = H / (float)SHAPE;
	auto solid = [&](int x, int u) { return u >= below && u < H && pixel(x, u - below); };
	auto put = [&](int i, int j, float front, float back, float from) {
		uint8_t* d = s.d[j * SHAPE + i];
		d[0] = (uint8_t)std::clamp(front + .5f, 0.f, 255.f), d[1] = (uint8_t)std::clamp(back + .5f, 0.f, 255.f), d[2] = (uint8_t)std::clamp(from + .5f, 0.f, 255.f);
	};
	if (kind == K_FLAT || kind == K_SOFT) {
		for (int j = 0; j < SHAPE; j++) for (int i = 0; i < SHAPE; i++) {
			const float u = (j + .5f) * ch, f = kind == K_FLAT ? u : std::min(u, (float)foot);
			put(i, j, f, f, kind == K_FLAT ? u : (float)foot);
		}
	} else if (kind == K_STAND) { // a body: thicker the farther from its outline
		static float d[SHAPE + 2][SHAPE + 2], t[SHAPE][SHAPE];
		for (auto& r : d) for (float& v : r) v = 0;
		for (int j = 0; j < SHAPE; j++) for (int i = 0; i < SHAPE; i++) {
			const int x = std::min(int((i + .5f) * cw), w - 1), u = std::min(int((j + .5f) * ch), H - 1);
			d[j + 1][i + 1] = solid(x, u) ? 1e6f : 0;
		}
		const float dg = sqrtf(cw * cw + ch * ch);
		for (int j = 1; j <= SHAPE; j++) for (int i = 1; i <= SHAPE; i++) d[j][i] = std::min({ d[j][i], d[j][i - 1] + cw, d[j - 1][i] + ch, d[j - 1][i - 1] + dg, d[j - 1][i + 1] + dg });
		for (int j = SHAPE; j > 0; j--) for (int i = SHAPE; i > 0; i--) d[j][i] = std::min({ d[j][i], d[j][i + 1] + cw, d[j + 1][i] + ch, d[j + 1][i + 1] + dg, d[j + 1][i - 1] + dg });
		const float R = std::clamp(std::min(w, h) * .3f, 8.f, 26.f), most = R * .62f;
		for (int j = 0; j < SHAPE; j++) for (int i = 0; i < SHAPE; i++) { const float q = 1 - std::min(d[j + 1][i + 1] / R, 1.f); t[j][i] = most * sqrtf(1 - q * q); }
		for (int j = 0; j < SHAPE; j++) for (int i = 0; i < SHAPE; i++) {
			float sum = 0, n = 0;
			for (int b = std::max(j - 1, 0); b <= std::min(j + 1, SHAPE - 1); b++) for (int a = std::max(i - 1, 0); a <= std::min(i + 1, SHAPE - 1); a++) sum += t[b][a], n++;
			const float u = (j + .5f) * ch, k = sum / n * std::clamp((u - foot) / 12, 0.f, 1.f);
			if (u < foot) put(i, j, u, u, (float)foot);
			else put(i, j, foot - k, foot + k, (float)foot);
		}
	} else { // what the game paints with its foot along its lower outline: rocks, stumps, walls
		float base[SHAPE], b[SHAPE];
		bool any[SHAPE];
		int lowest = H;
		for (int i = 0; i < SHAPE; i++) {
			const int x0 = i * w / SHAPE, x1 = std::max(x0 + 1, (i + 1) * w / SHAPE);
			int low = H;
			for (int x = x0; x < x1; x++) for (int u = below; u < low; u++) if (solid(x, u)) low = u;
			any[i] = low < H, base[i] = (float)low, lowest = std::min(lowest, low);
		}
		const float deep = std::clamp(h * .38f, 6.f, 44.f), most = lowest + std::max(h * .4f, 12.f);
		for (int i = 0; i < SHAPE; i++) if (any[i] && base[i] > most) any[i] = false; // hangs over
		for (int i = 0; i < SHAPE; i++) {
			int l = i, r = i;
			while (l >= 0 && !any[l]) l--;
			while (r < SHAPE && !any[r]) r++;
			b[i] = l < 0 && r >= SHAPE ? (float)lowest : l < 0 ? base[r] : r >= SHAPE ? base[l] : l == r ? base[i] : base[l] + (base[r] - base[l]) * (i - l) / (r - l);
		}
		for (int i = 0; i < SHAPE; i++) base[i] = (b[std::max(i - 1, 0)] + 2 * b[i] + b[std::min(i + 1, SHAPE - 1)]) / 4;
		for (int j = 0; j < SHAPE; j++) for (int i = 0; i < SHAPE; i++) {
			const float u = (j + .5f) * ch, lean = deep * .5f, up = std::clamp((u - base[i]) / std::max(H - base[i], 1.f), 0.f, 1.f);
			const float f = u < base[i] ? u : base[i] + lean * up;
			put(i, j, f, u < base[i] ? u : base[i] + deep - (deep - lean) * up, base[i]);
		}
	}
	return shape_add(s);
}


// ---------------------------------------------------------------- the land
static float hash(int x, int y)
{
	uint32_t n = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
	n = (n ^ n >> 13) * 1274126177u;
	return ((n ^ n >> 16) & 0xffff) / 65535.f;
}
static float noise(float x, float y)
{
	const float fx = floorf(x), fy = floorf(y);
	const int i = (int)fx, j = (int)fy;
	float u = x - fx, v = y - fy;
	u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
	const float a = hash(i, j), b = hash(i + 1, j), c = hash(i, j + 1), d = hash(i + 1, j + 1);
	return (a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v;
}
static float smooth(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }

struct Kit { // a battlefield's surroundings, by T_..
	const char *tall, *low; // what grows there: Oak, Pine, Dead, Willow, pAlm, Bush, Rock, Spike, Cactus, crYstal
	int many;               // tall ones
	float hills, sky[2][3], rock[4]; uint32_t leaf[3];
};
static const Kit KITS[12] = {
	{ "OPOPO", "BBROB", 260, 1, { { .32f, .48f, .68f }, { .70f, .74f, .74f } }, { .44f, .38f, .33f, .6f }, { 0x5c7a2c, 0xa8702c, 0x7d8434 } },
	{ "RRAC", "RRBRC", 60, .8f, { { .38f, .56f, .78f }, { .90f, .82f, .66f } }, { .72f, .52f, .34f, 0 }, { 0x6d8c3c, 0x7f9440, 0x5c7a34 } },
	{ "OOOPP", "BBBRO", 280, 1, { { .28f, .48f, .74f }, { .72f, .80f, .84f } }, { .42f, .42f, .40f, .8f }, { 0x4e7f2a, 0x6b9434, 0x3f6d2c } },
	{ "PPPPD", "PRRBP", 260, 1.2f, { { .44f, .60f, .84f }, { .84f, .89f, .95f } }, { .46f, .48f, .54f, 1.6f }, { 0x35583c, 0x2f5040, 0x3f6242 } },
	{ "WWDWO", "BBDRB", 170, .35f, { { .30f, .38f, .38f }, { .50f, .56f, .47f } }, { .30f, .32f, .26f, 0 }, { 0x4d6a30, 0x5f7434, 0x3f5a30 } },
	{ "ODODR", "BRRBR", 130, 1, { { .36f, .50f, .70f }, { .80f, .75f, .62f } }, { .55f, .43f, .31f, 0 }, { 0x7d8434, 0x8c7c30, 0x66752c } },
	{ "SSSR", "RSRYR", 170, 1.4f, { { .03f, .03f, .05f }, { .10f, .10f, .14f } }, { .30f, .29f, .34f, 0 }, { 0x4aa8ff, 0x9a60ff, 0x40e0c0 } },
	{ "DDRS", "RRDRR", 130, 1.2f, { { .15f, .08f, .08f }, { .46f, .21f, .12f } }, { .17f, .13f, .13f, 0 }, { 0x403030, 0x403030, 0x403030 } },
	{ "R", "R", 0, 0, { { .26f, .46f, .74f }, { .72f, .81f, .88f } }, { .42f, .42f, .40f, 0 }, { 0x4e7f2a, 0x6b9434, 0x3f6d2c } },
	{ "OOP", "BBR", 200, 1, { { .28f, .48f, .74f }, { .72f, .80f, .84f } }, { .42f, .42f, .40f, .8f }, { 0x4e7f2a, 0x6b9434, 0x3f6d2c } },
	{ "PPOPO", "BRRBP", 240, 1.4f, { { .28f, .48f, .74f }, { .72f, .80f, .84f } }, { .45f, .44f, .43f, 1.2f }, { 0x44702c, 0x5b8432, 0x3a6034 } },
	{ "DDR", "RRCDR", 90, .9f, { { .42f, .48f, .58f }, { .82f, .68f, .52f } }, { .58f, .40f, .27f, 0 }, { 0x7d7434, 0x8c7c30, 0x66652c } },
};
static void make_plants(MapData& m, const Kit& k, uint32_t seed)
{
	int n = 0;
	auto rnd = [&] { return hash((int)(seed & 0xffff), ++n * 31 + 7); };
	auto put = [&](const char* set, float x, float y, float size) {
		const char c = set[std::min((int)(rnd() * strlen(set)), (int)strlen(set) - 1)];
		static const struct { char c; int first, n; float wide, high, size; } K[] = { { 'O', M_OAK, 3, 84, 300, .95f }, { 'P', M_PINE, 3, 58, 360, .92f }, { 'D', M_DEAD, 2, 60, 250, .85f }, { 'W', M_WILLOW, 2, 84, 280, .95f }, { 'A', M_PALM, 2, 70, 280, .8f },
			{ 'B', M_BUSH, 2, 36, 40, 1.1f }, { 'R', M_ROCK, 3, 46, 40, .8f }, { 'S', M_SPIKE, 2, 60, 210, 1.1f }, { 'C', M_CACTUS, 1, 30, 150, .8f }, { 'Y', M_CRYSTAL, 1, 24, 78, .9f } };
		const auto* q = K;
		while (q->c != c) q++;
		size *= q->size * (.75f + .5f * rnd());
		if (c == 'R' && set == k.tall) size *= 2.4f;
		if (c == 'S' && set == k.low) size *= .4f;
		const float wide = q->wide * size, high = q->high * size;
		if (x + wide > -26 && x - wide < PAINT_W + 26 && y > 30 - high * .1f) return;                            // the field, and what's before it
		if (y > 170 - high && x > -60 - (y - 170 + high) * .8f && x < PAINT_W + 60 + (y - 170 + high) * .8f) return; // would stand in the view
		if (m.siege && x + wide > 380 && y > 10) return;                                                        // the town
		for (const Plant& o : m.plants) { const float dx = o.x - m.ox - x, dy = (o.y - m.oy - y) * 1.3f, d = wide * .55f + (o.kind < M_BUSH && o.kind != M_ROCK ? 40 : 18) * o.size; if (dx * dx + dy * dy < d * d) return; }
		const float z = land_height(m.land[0], m.ox + x, m.oy + y);
		if (z > 300 || (m.land[0].shore[((size_t)(m.oy + y) / 4) * m.land[0].sw + (size_t)(m.ox + x) / 4] > -4)) return;
		uint32_t col = k.leaf[std::min((int)(rnd() * 3), 2)];
		Plant p = { m.ox + x, m.oy + y, z - 1, rnd() * 6.28f, 0, 0, 0, size, q->first + std::min((int)(rnd() * q->n), q->n - 1) };
		const float l = c == 'P' ? .62f : 1.05f, a = .85f + .3f * rnd();
		p.r = (col >> 16 & 255) / 255.f * l * a, p.g = (col >> 8 & 255) / 255.f * l * (.92f + .16f * rnd()), p.b = (col & 255) / 255.f * l * a;
		if (c == 'R' || c == 'S') p.r = k.rock[0] * a, p.g = k.rock[1] * a, p.b = k.rock[2] * a;
		if (c == 'C') p.r = .33f * a, p.g = .47f * a, p.b = .20f * a;
		m.plants.push_back(p);
	};
	if (!m.deck) {
		for (int i = 0; i < 70; i++) put(k.tall, -330 + 1300 * rnd(), -40 - 150 * rnd(), 1.f);  // the edge of the wood
		for (int i = 0; i < 60; i++) put(k.tall, rnd() > .5f ? -90 - 260 * rnd() : PAINT_W + 90 + 260 * rnd(), -60 + 360 * rnd(), .9f);
		for (int i = 0, t = 0; i < k.many * 3 && t < k.many; i++) { const float x = -1300 + 3240 * rnd(), y = -60 - 1000 * rnd(); if (noise(x / 210 + 40, y / 190 + 20) > .40f) put(k.tall, x, y, 1.1f), t++; }
		for (int i = 0; i < 130; i++) put(k.low, -480 + 1600 * rnd(), 34 - 220 * rnd() * rnd(), 1);
		for (int i = 0; i < 110; i++) put(k.low, rnd() > .5f ? -36 - 420 * rnd() : PAINT_W + 36 + 420 * rnd(), -60 + 700 * rnd(), .9f);
	}
	// what burns at night
	static const float LAND[][2] = { { -34, 40 }, { 150, 28 }, { 320, 22 }, { 490, 28 }, { 674, 40 }, { -62, 240 }, { 702, 240 }, { -80, 435 }, { 720, 435 }, { 170, 525 }, { 470, 525 } };
	static const float TOWN[][2] = { { -34, 40 }, { 150, 28 }, { 320, 22 }, { -62, 240 }, { -80, 435 }, { 170, 525 }, { 384, 216 }, { 384, 296 }, { 600, 196 }, { 600, 318 }, { 740, 210 } };
	static const float SHIP1[][3] = { { -140, -90, 38 }, { 260, -90, 38 }, { 600, -90, 38 }, { 980, -90, 38 }, { 150, 0, 96 }, { 690, 0, 96 }, { -70, 512, 19 }, { 200, 512, 19 }, { 600, 512, 19 }, { 870, 512, 19 }, { -232, 262, 90 }, { 1052, 262, 90 } };
	auto lamp = [&](float x, float y, float z, int kind) { m.plants.push_back({ m.ox + x, m.oy + y, z, kind == M_LAMP ? 0 : rnd() * 6.28f, .13f, .12f, .12f, 1, kind }); };
	if (m.deck) for (auto& t : SHIP1) lamp(t[0] + SHIP_X, t[1], t[2], M_LAMP);
	else for (auto& t : m.siege ? TOWN : LAND) lamp(t[0], t[1], land_height(m.land[0], m.ox + t[0], m.oy + t[1]) - 1, M_TORCH);
	logf("battlefield: ground %d, siege %d, deck %d, %u things around", m.ground, m.siege, m.deck, (unsigned)m.plants.size());
}
static float island(float x, float y) { const float a = (x - 760) / 330, b = (y + 1010) / 95, c = (x + 420) / 190, d = (y + 1060) / 70; return expf(-a * a - b * b) + .7f * expf(-c * c - d * d); } // on the horizon
static float aboard(float x, float y) // how far from the hull; below 0: on it
{
	x -= SHIP_X;
	const float t = std::max({ (x - 1000) / 420, (-x - 420) / 420, 0.f }), w = SHIP_R - (SHIP_R - 20) * std::min(t * t, 1.f);
	return std::max(fabsf(y - SHIP_Y) - w, std::max(x - 1420, -x - 640));
}
static void raise(MapData& m, const Mound& q, std::vector<float>& up) // the picture goes over the land it shows; up: how high that is, by the picture's pixels
{
	std::vector<float> low(q.w), high(q.w);
	for (int x = 0; x < q.w; x++) {
		int a = q.h, b = -1;
		for (int y = 0; y < q.h; y++) if (q.px[(size_t)y * q.w + x] >> 24) a = std::min(a, y), b = y;
		low[x] = (float)b, high[x] = (float)std::min(a, b);
	}
	for (int x = 0; x < q.w; x++) {
		float b = 0, t = 0, n = 0;
		for (int i = std::max(x - 4, 0); i <= std::min(x + 4, q.w - 1); i++) if (low[i] >= 0) b += low[i], t += high[i], n++;
		if (n == 0 || q.x + x < 0 || q.x + x >= PAINT_W) continue;
		b /= n, t /= n;
		const float all = b - t, h = std::min(all * .55f, 40.f), front = std::min(all * .35f, 20.f), back = t + h;
		for (int g = (int)back - 12; g <= (int)b; g++) {
			const float d = b - g, z = d < front ? h * smooth(0, front, d) : g < back ? h * smooth(-13, 0, g - back) : h;
			const int row = (int)(d < front ? b - d * h / front : g < back ? t + 2 : b - h - (d - front) / std::max(b - front - back, 1.f) * (b - h - t)), y = q.y + g;
			if (y < 0 || y >= PAINT_H) continue;
			uint32_t c = 0;
			for (int k = 0; k < 7 && !(c >> 24); k++) c = q.px[(size_t)std::clamp(row + (k & 1 ? -(k + 1) / 2 : k / 2) * 2, 0, q.h - 1) * q.w + x];
			if (!(c >> 24)) continue;
			uint32_t& o = m.paint[(size_t)y * PAINT_W + q.x + x];
			const float a = std::clamp(std::min(d, z) / 4, 0.f, 1.f);
			uint32_t r = 0xff000000;
			for (int i = 0; i < 24; i += 8) r |= (uint32_t)((o >> i & 255) * (1 - a) + (c >> i & 255) * a) << i;
			o = r, up[(size_t)y * PAINT_W + q.x + x] = z;
		}
	}
}
std::shared_ptr<MapData> make_arena(const Arena& a)
{
	auto p = std::make_shared<MapData>();
	MapData& m = *p;
	static uint32_t id = 0x80000000;
	m.id = ++id, m.w = 112, m.h = 80, m.ox = OX, m.oy = OY;
	m.cell.resize((size_t)m.w * m.h * 4);
	m.ground = a.ground, m.siege = a.siege, m.deck = a.ground == T_WATER ? a.isSunken ? 2 : 1 : 0, m.top = a.top, m.paint = a.paint, m.bare = a.bare;
	Kit kit = KITS[std::clamp(m.ground, 0, 11)];
	if (a.hasMountains) kit.hills *= 1.35f, kit.many = kit.many * 2 / 5;
	if (a.isBeach) kit.hills = .3f, kit.many = 40, kit.tall = "A", kit.low = "BRBBR";
	memcpy(m.sky, kit.sky, sizeof m.sky), memcpy(m.rock, kit.rock, sizeof m.rock);
	if (a.isSunken) for (int i = 0; i < 3; i++) m.sky[0][i] = m.sky[0][i] * .15f + (i == 2 ? .16f : i == 1 ? .09f : .02f), m.sky[1][i] = i == 2 ? .42f : i == 1 ? .30f : .08f;
	double sum[3] = {};
	for (int y = 130; y < PAINT_H; y++) for (int x = 0; x < PAINT_W; x++) for (int i = 0; i < 3; i++) sum[i] += m.bare[(size_t)y * PAINT_W + x] >> (8 * i) & 255;
	m.avg = 0xff000000;
	for (int i = 0; i < 3; i++) m.avg |= (uint32_t)(sum[i] / ((PAINT_H - 130) * PAINT_W)) << (8 * i);
	if (a.ground == T_SAND && !a.isBeach) kit.hills = 1.7f, kit.many = 22; // dunes
	std::vector<float> up((size_t)PAINT_W * PAINT_H);
	for (const Mound& q : a.mounds) raise(m, q, up);
	if (m.deck) m.avg = 0xff5c4426; // (what the rays see between the waves)
	// the land: level where they fight, hills around
	Land& l = m.land[0];
	l.w = m.w * 4 + 1, l.h = m.h * 4 + 1, l.z.resize((size_t)l.w * l.h), l.sw = m.w * 8, l.sh = m.h * 8, l.shore.assign((size_t)l.sw * l.sh, -100.f);
	const float amp = kit.hills;
	auto ridge = [](float x, float y) { float s = 0, a = .55f; for (int k = 0; k < 4; k++, x = x * 2.03f + 11, y = y * 2.03f + 7, a *= .5f) { const float n = 1 - fabsf(2 * noise(x, y) - 1); s += a * n * n; } return s; };
	auto out = [&](float x, float y) { const float dx = std::max({ -x, x - PAINT_W, 0.f }), dy = std::max({ 40 - y, y - PAINT_H, 0.f }); return sqrtf(dx * dx + dy * dy); };
	for (int j = 0; j < l.h; j++) for (int i = 0; i < l.w; i++) {
		const float x = i * 8.f - m.ox, y = j * 8.f - m.oy, d = out(x, y), south = 1 - .85f * smooth(PAINT_H - 200, PAINT_H + 100, y);
		const float n = noise(i / 38.f + 5, j / 30.f) * .65f + noise(i / 14.f, j / 14.f + 9) * .35f;
		const float far_ = std::max(smooth(0, 1, (-y - 430) / 760), .75f * south * smooth(0, 1, (std::max(-x, x - PAINT_W) - 520) / 640));
		float z = amp * south * smooth(30, 420, d) * n * 95 + amp * far_ * (70 + 640 * ridge(x / 520 + 3, y / 520 + 8));
		if (m.siege) z *= 1 - smooth(350, 430, x) * smooth(-30, 40, y);
		if (m.deck) z = aboard(x, y) < -3 ? 0.f : std::max(-130.f, m.deck > 1 ? -95 + 34 * n : -130 + island(x, y) * (150 + 260 * ridge(x / 240 + 3, y / 240 + 8)));
		if (x > -8 && y > -8 && x < PAINT_W + 8 && y < PAINT_H + 8 && !a.mounds.empty()) {
			float sum = 0;
			for (int v = -4; v < 5; v++) for (int u = -4; u < 5; u++) if (const int X = (int)x + u, Y = (int)y + v; X >= 0 && Y >= 0 && X < PAINT_W && Y < PAINT_H) sum += up[(size_t)Y * PAINT_W + X];
			z += sum / 81;
		}
		l.z[(size_t)j * l.w + i] = z;
	}
	if (m.deck || m.ground == T_SWAMP || a.isBeach || !a.ponds.empty()) for (int j = 0; j < l.sh; j++) for (int i = 0; i < l.sw; i++) {
		const float x = i * 4.f + 2 - m.ox, y = j * 4.f + 2 - m.oy, d = out(x, y), n = noise(i / 23.f + 3, j / 15.f) * .7f + noise(i / 7.f, j / 6.f) * .3f;
		l.shore[(size_t)j * l.sw + i] = m.deck > 1 ? -100.f : m.deck ? std::min(aboard(x, y) * 1.2f, 60 - 150 * island(x, y)) : m.ground == T_SWAMP ? (n - .60f - .5f * (1 - smooth(15, 90, d))) * 90 : -100.f; // (the pools end before the field, each with its own shore)
		if (float& w = l.shore[(size_t)j * l.sw + i]; !m.deck) {
			if (a.isBeach) w = std::max(w, std::min((-235 - y + (n - .5f) * 120) * .7f, 60.f));
			for (const Pond& p : a.ponds) { const float q = hypotf((x - p.x) / p.w, (y - p.y) / p.h) + (n - .5f) * .16f; w = std::max(w, (1 - q) * std::min(p.w, p.h) * .8f); }
		}
	}
	if (!m.deck) for (int j = 0; j < l.h; j++) for (int i = 0; i < l.w; i++) // beds for the water
		if (const float w = l.shore[(size_t)std::min(j * 2, l.sh - 1) * l.sw + std::min(i * 2, l.sw - 1)]; w > -4) { float& z = l.z[(size_t)j * l.w + i]; z = std::min(z, -w * .9f - 3); }
	if (m.siege && a.hasMoat) { // the moat: a ditch along its hexes with water in it, and on around the town
		auto deep = [](float x, float y) {
			static const float P[][2] = { { 1100, -10 }, { 560, -10 }, { 462, 12 }, { 438, 46 }, { 419, 88 }, { 397, 130 }, { 375, 172 }, { 353, 214 }, { 331, 256 }, { 353, 298 }, { 375, 340 }, { 397, 382 }, { 419, 424 }, { 446, 480 }, { 500, 524 }, { 600, 544 }, { 1100, 550 } };
			float d = 1e9f;
			for (size_t i = 0; i + 1 < std::size(P); i++) {
				const float ax = P[i][0], ay = P[i][1], bx = P[i + 1][0] - ax, by = P[i + 1][1] - ay, t = std::clamp(((x - ax) * bx + (y - ay) * by) / (bx * bx + by * by), 0.f, 1.f);
				d = std::min(d, hypotf(x - ax - bx * t, y - ay - by * t));
			}
			return d + (noise(x / 13, y / 11) - .5f) * 9; // (its banks aren't straight)
		};
		for (int j = 0; j < l.h; j++) for (int i = 0; i < l.w; i++) l.z[(size_t)j * l.w + i] -= MOAT * (1 - smooth(9, 27, deep(i * 8.f - m.ox, j * 8.f - m.oy)));
		for (int j = 0; j < l.sh; j++) for (int i = 0; i < l.sw; i++) l.shore[(size_t)j * l.sw + i] = std::max(l.shore[(size_t)j * l.sw + i], (17 - deep(i * 4.f + 2 - m.ox, j * 4.f + 2 - m.oy)) * 1.6f);
	}
	make_plants(m, kit, a.seed);
	g_bcam = { -.55f, -.22f, .62f, 0, 0 }, g_bcam_to = { 0, 0, 1, 0, 0 };
	return p;
}

// ---------------------------------------------------------------- the mouse
// The heroes at the edge can be clicked. And with battle_aim a creature's body means the creature: our low camera hides three rows of
// hexes behind it, the ground seen beside it doesn't. Left, right, top and bottom of the body are those of its hex: the side to attack from.
static void body_hit(const World& w, const Camera& c, float u, float v, const std::vector<Body>& bodies, float& x, float& y)
{
	float best = 1e9f;
	const float gx = x, gy = y;
	for (const Spr& s : w.spr) {
		const Body* b = nullptr;
		for (const Body& q : bodies) if (q.uid == s.uid && !(s.fx & FX_FLAT)) b = &q;
		if (s.type != 1 && (!cfg.battle_aim || !b)) continue;
		float side, up, t;
		if (!camera_on_thing(c, s.ax, s.ay, 0, u, v, side, up, t)) continue;
		const float px = s.ax + side - s.x, py = s.y - (s.ay - up) - s.oy; // in the picture, from its lower left
		if (px < 0 || py < 0 || px >= s.w || py >= s.h || t > best) continue;
		if (b) {
			const float ax = w.map->ox + b->ax, bx = w.map->ox + b->bx, hy = w.map->oy + b->y;
			if (fabsf(gy - hy) < 21 && gx > std::min(ax, bx) - 22 && gx < std::max(ax, bx) + 22) { best = t, x = gx, y = gy; continue; } // on its hex anyway
			const float X = s.ax + side;
			if (X < std::min(ax, bx) - 26 || X > std::max(ax, bx) + 26 || !(atlas_solid(s, (int)px, (int)py) || atlas_solid(s, (int)px - 4, (int)py) || atlas_solid(s, (int)px + 4, (int)py) || atlas_solid(s, (int)px, (int)py - 4) || atlas_solid(s, (int)px, (int)py + 4))) continue; // (a wing, a spear: the hex behind)
			const float m = fabsf(X - ax) <= fabsf(X - bx) ? ax : bx, dx = std::clamp(X - m, -19.f, 19.f), top = 23 - .5f * fabsf(dx);
			best = t, x = m + dx, y = hy + std::clamp(24 - 48 * std::clamp(up / (s.h * .9f), 0.f, 1.f), -top, top);
			continue;
		}
		best = t, x = s.ax + side, y = s.ay - up;
	}
}
static bool in_box(const Camera& c, float u, float v, const float mid[3], const float half[3]) // the ray through that point of the view meets a box
{
	float e[3], d[3], a = 0, b = 1e9f;
	camera_ray(c, u, v, e, d);
	for (int i = 0; i < 3; i++) {
		const float k = 1 / (fabsf(d[i]) < 1e-6f ? 1e-6f : d[i]), p = (mid[i] - half[i] - e[i]) * k, q = (mid[i] + half[i] - e[i]) * k;
		a = std::max(a, std::min(p, q)), b = std::min(b, std::max(p, q));
	}
	return a <= b;
}
bool battle_pick(float u, float v, const std::vector<Body>& bodies, float& x, float& y)
{
	const auto w = scene_latest();
	if (!g_battle_shown || !w || !w->battle) return false;
	const MapData& m = *w->map;
	const Camera c = battle_camera(*w);
	x = w->cx, y = m.oy + 2.f;
	camera_pick(c, m.land[0], u, v, x, y), body_hit(*w, c, u, v, bodies, x, y);
	x -= m.ox, y -= m.oy;
	const float mid[3] = { m.ox + KEEP_X, m.oy + KEEP_Y, 90 }, half[3] = { 62, 56, 94 };
	if (w->battle->siege.town >= 0 && w->battle->siege.part[PART_KEEP] && x > 560 && in_box(c, u, v, mid, half)) x = 605, y = 225; // where the game has it
	x = std::clamp(x, 0.f, PAINT_W - 1.f), y = std::clamp(y, 0.f, PAINT_H - 1.f);
	return true;
}
void battle_turn(float dx, float dy, float zoom)
{
	g_bcam_to.yaw = std::clamp(g_bcam_to.yaw - dx * .0035f, -.85f, .85f), g_bcam_to.pitch = std::clamp(g_bcam_to.pitch + dy * .0025f, -.42f, .7f);
	g_bcam_to.zoom = std::clamp(g_bcam_to.zoom * zoom, .5f, 3.f);
}
bool battle_drag(const SDL_Event& e, int x, int y)
{
	static bool held, moved;
	static int lx, ly;
	static uint32_t last;
	if (!g_battle_shown) { held = false; return false; }
	switch (e.type) {
	case SDL_MOUSEWHEEL:
		if (!e.wheel.y || !picture_is_map(g_mouse_u, g_mouse_v)) return false;
		battle_turn(0, 0, powf(1.12f, (float)e.wheel.y));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (e.button.button != SDL_BUTTON_MIDDLE) return false;
		if (SDL_GetTicks() - last < 400 && !moved) g_bcam_to = { 0, 0, 1, 0, 0 };
		held = true, moved = false, lx = x, ly = y, last = SDL_GetTicks();
		return true;
	case SDL_MOUSEBUTTONUP:
		if (e.button.button != SDL_BUTTON_MIDDLE) return false;
		held = false;
		return true;
	case SDL_MOUSEMOTION:
		if (!held) return false;
		if (!(e.motion.state & SDL_BUTTON_MMASK)) { held = false; return false; }
		if (abs(x - lx) + abs(y - ly) > 2) moved = true;
		battle_turn((float)(x - lx), (float)(y - ly), 1);
		lx = x, ly = y;
		return true;
	}
	return false;
}
}
