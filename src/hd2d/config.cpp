// The settings: their table, and heroes2-3d.ini in fheroes2's own folder.
#include "hd2d.h"
#include "config.h"
#include <SDL.h>
#include <algorithm>
#include <filesystem>
#include <mutex>
namespace hd {

Config cfg;
#define I(k, label, help, lo, hi, items) { #k, label, help, lo, hi, &Config::k, nullptr, items }
#define F(k, label, help, lo, hi) { #k, label, help, lo, hi, nullptr, &Config::k, nullptr }
#define H(label) { nullptr, label, nullptr, 0, 0, nullptr, nullptr, nullptr }
const Opt OPTS[] = {
	H("Picture"),
	I(on, "HD picture", "Off: the game's own flat picture (Ctrl+Shift+O switches)", 0, 1, nullptr),
	I(fps_limit, "FPS limit", "0: none. Ctrl+click to type a number", 0, 500, nullptr),
	I(background_fps, "FPS in the background", "While another program is in front; 0: as in front. Minimized the game draws nothing", 0, 120, nullptr),
	I(clear_text, "Clearer text", "Improves bitmap interface scaling, settings text and creature counts.", 0, 1, nullptr),
	F(render_scale, "3D resolution", "Relative to the window", .5f, 2),
	I(dynamic_fps, "Resolution follows FPS", "Lowers the 3D resolution, down to half the window, until the graphics card manages this many FPS; 0: off. Not with DLSS or FSR", 0, 240, nullptr),
	I(dlss, "Upscaling", "NVIDIA DLSS (RTX cards) or AMD FSR; the button above gets their files", 0, 5, "Off\0Native\0Quality\0Balanced\0Performance\0Ultra performance\0"),
	I(upscaler, "Upscaler", "Automatic: DLSS if it can run, else FSR", 0, 2, "Automatic\0NVIDIA DLSS\0AMD FSR\0"),
	F(nr_stability, "Flicker reduction", "Stabilize scrolling and protect moving contours. Zero bypasses the filter.", 0, 1),
	I(dlss5, "DLSS 5 neural rendering", "Unofficial; needs your own copy of NVIDIA's nvngx_dlssnr.dll", 0, 1, nullptr),
	I(taa, "Anti-aliasing (TAA)", "When upscaling is off or missing", 0, 1, nullptr),
	F(sharpen, "Sharpening", nullptr, 0, 1),
	I(map_filter, "Map art filter", "How the adventure map's ground and objects are enlarged", 0, 6, "Default\0" "Hermite\0ScaleFX\0Linear Sharper\0Cubic\0Lanczos\0super-xBR\0"),
	I(smooth, "Smooth motion", "Heroes and scrolling between two of the game's steps", 0, 1, nullptr),
	I(animation_interp, "World animation", "Adventure objects, heroes, town buildings and battle effects. Leaves the game clock unchanged.", 0, 3, "Off\0" "2x\0" "4x\0Adaptive\0"),
	I(perf_overlay, "Show the frame rate", "In the corner, with the 3D resolution and its time on the graphics card", 0, 1, nullptr),
	H("Camera"),
	F(pitch, "Angle", "Degrees down", 28, 75),
	F(fov, "Field of view", "Larger: stronger perspective", 10, 60),
	F(zoom, "Zoom", "The mouse wheel over the map", .6f, 3),
	I(hero_center, "Hero in the middle", "The chosen hero stays in the middle of the screen while walking, also at the edges of the map", 0, 1, nullptr),
	F(edge_room, "Room beyond the map", "How far you can look past its edges. 0: hardly any, 1: until the edge is in the middle of the screen", 0, 1),
	F(tall, "Height of things", "1: as the artists drew them", .6f, 1.4f),
	H("Battles"),
	I(battle, "Battles in 3D", "Off: the game's own picture", 0, 1, nullptr),
	I(battle_aim, "Mouse points at", "Hexes: the one under the cursor, as in the original game. Creatures: their whole body, also where it hides the hexes behind it", 0, 1, "Hexes\0Creatures\0"),
	I(creature_interp, "Creature animation", "Adds poses between creature frames without changing combat speed. Adaptive follows the render frame rate.", 0, 3, "Off\0" "2x\0" "4x\0Adaptive\0"),
	I(battle_filter, "Art filter", "How the creatures, the obstacles and the ground are enlarged", 0, 6, "Default\0" "Hermite\0ScaleFX\0Linear Sharper\0Cubic\0Lanczos\0super-xBR\0"),
	F(battle_pitch, "Camera angle", "Middle mouse button turns the view, twice puts it back; the wheel zooms", 15, 75),
	F(battle_fov, "Field of view", nullptr, 15, 70),
	F(battle_zoom, "Zoom", nullptr, .6f, 3),
	F(battle_tall, "Height of things", "Creatures, heroes, obstacles: 1 as the artists drew them, from every angle", .6f, 1.6f),
	F(battle_hexes, "Hexagons", "How strongly the grid and reachable hexes shine", 0, 2),
	F(battle_grass, "Grass", nullptr, 0, 2),
	I(field_3d, "3D ground", "The battlefield's ground gets a relief: depth when the camera moves, light and shadows on every bump. The map has its own values, under Ground and water", 0, 1, nullptr),
	F(field_depth, "Depth (parallax)", "How far it goes down between the bumps, in the game's pixels. 0: only light and shadow", 0, 60),
	F(field_light, "Relief", "How strongly the sun and the fires shape the bumps", 0, 6),
	F(field_shadow, "Shadows of the bumps", nullptr, 0, 4),
	F(field_hollows, "Dark hollows", "Darker between the bumps, brighter on top", 0, 5),
	F(field_bumps, "Size of the bumps", "Small: sharp and gritty. Large: soft and broad", .25f, 8),
	F(field_own, "Stones, ripples, cracks", "What the artists had no pixels for, by the kind of ground. 0: only what they painted", 0, 4),
	H("Towns"),
	I(town, "Towns in 3D", "Off: the game's own picture.", 0, 1, nullptr),
	I(town_filter, "Art filter", "How the painting and its buildings are enlarged", 0, 6, "Default\0" "Hermite\0ScaleFX\0Linear Sharper\0Cubic\0Lanczos\0super-xBR\0"),
	F(town_sway, "Slow camera movement", "0: the camera stands still", 0, 2),
	F(town_follow, "Camera follows the mouse", "0: it doesn't", 0, 2),
	I(town_light, "Town lighting", nullptr, 0, 2, "Weekly cycle\0Day\0Evening\0"),
	F(town_dusk, "Evening", "How dark the last two days of the week get, with lit windows; 0: always day", 0, 1),
	F(town_sun, "Sun direction", "Turned from where each town's painter had it, degrees", -180, 180),
	F(town_life, "Birds, snow, embers", nullptr, 0, 2),
	F(town_smoke, "Smoke and mist", nullptr, 0, 2),
	H("Ray tracing"),
	I(rt, "Ray tracing", "Needs a card with DirectX ray tracing", 0, 1, nullptr),
	I(rt_shadows, "Traced sun shadows", nullptr, 0, 1, nullptr),
	I(rt_ao, "Traced ambient occlusion", nullptr, 0, 1, nullptr),
	F(rt_gi, "Bounced light", nullptr, 0, 2),
	F(rt_reflections, "Water reflections", nullptr, 0, 2),
	F(rt_ao_radius, "Occlusion reach", nullptr, 20, 300),
	I(rt_rays, "Rays per pixel", nullptr, 1, 8, nullptr),
	F(rt_scale, "Tracing resolution", nullptr, .25f, 1),
	H("DLSS 5"),
	F(nr_strength, "Strength", nullptr, 0, 2),
	F(nr_colour, "Colour", "How much of the model's colour (0: only its detail)", 0, 2),
	F(nr_guard, "Brightening cap", nullptr, 1, 8),
	I(nr_style, "Style", nullptr, 0, 2, "Default\0Natural\0Cinematic\0"),
	I(nr_preset, "Model preset", nullptr, 0, 3, nullptr),
	F(nr_intensity, "Intensity", nullptr, 0, 3),
	F(nr_structure, "Structure", nullptr, 0, 3),
	F(nr_tone, "Tone", nullptr, 0, 3),
	I(nr_scale, "Model resolution %", nullptr, 33, 100, nullptr),
	H("Light and shadow"),
	F(sun, "Sunlight", "0: night, only fires, magic and lamps give light", 0, 2),
	F(sky, "Sky light", "What the sun doesn't reach: lower for darker shadows, higher for a bright night", 0, 3),
	F(sun_elevation, "Sun height", nullptr, 10, 85),
	F(sun_azimuth, "Sun direction", "Clockwise from the top of the map", 0, 360),
	I(shadows, "Sun shadows", nullptr, 0, 2, "Off\0Medium\0High\0"),
	F(shadow_strength, "Shadow strength", nullptr, 0, 1),
	F(shadow_softness, "Shadow softness", nullptr, .3f, 4),
	F(contact, "Contact shadows", "Where things meet the ground", 0, 1),
	F(ao, "Ambient occlusion", nullptr, 0, 2),
	F(ao_radius, "Occlusion size", nullptr, 10, 200),
	F(lights, "Fire and magic light", nullptr, 0, 3),
	F(relief, "Sprite relief", nullptr, 0, 2),
	H("Ground and water"),
	F(detail, "Ground detail", nullptr, 0, 2),
	I(ground_3d, "3D ground", "The map's ground gets a relief: depth when the camera moves, light and shadows on every bump. Battlefields have their own values, under Battles", 0, 1, nullptr),
	F(ground_depth, "Depth (parallax)", "How far it goes down between the bumps, in the game's pixels. 0: only light and shadow", 0, 60),
	F(ground_light, "Relief", "How strongly the sun and the fires shape the bumps", 0, 6),
	F(ground_shadow, "Shadows of the bumps", nullptr, 0, 4),
	F(ground_hollows, "Dark hollows", "Darker between the bumps, brighter on top", 0, 5),
	F(ground_bumps, "Size of the bumps", "Small: sharp and gritty. Large: soft and broad", .25f, 8),
	F(ground_own, "Stones, ripples, cracks", "What the artists had no pixels for, by the kind of ground. 0: only what they painted", 0, 4),
	I(ground_quality, "Relief quality", "On the map and in battles; lower is faster", 0, 3, "Low\0Medium\0High\0Ultra\0"),
	F(wave_height, "Waves", nullptr, 0, 2.5f),
	F(water_scale, "Water scale", "Larger: broader waves and a pattern that repeats less often", .4f, 4),
	F(foam, "Foam", nullptr, 0, 2),
	F(water_clarity, "Water clarity", nullptr, .2f, 3),
	F(mirror, "Things in the water", "How clearly the water shows what stands at it and floats on it", 0, 2),
	H("Atmosphere"),
	F(exposure, "Exposure", nullptr, .5f, 2),
	F(contrast, "Contrast", nullptr, .7f, 1.5f),
	F(saturation, "Saturation", nullptr, 0, 2),
	F(bloom, "Bloom", nullptr, 0, 1.5f),
	F(shafts, "Sun shafts", nullptr, 0, 1.5f),
	F(haze, "Haze", nullptr, 0, 1.5f),
	I(fog_smoke, "Fog of war", "What lies over the unexplored (Ctrl+Shift+F: the next one)", 0, 2, "Black\0Clouds\0Starfield\0"),
	I(map_border, "Map border", nullptr, 0, 4, "None\0Stone and gold\0Walnut and brass\0Gilded ornaments\0Marble and silver\0"),
	F(map_mist, "Drifting ground mist", nullptr, 0, 1),
	F(cloud_height, "Cloud height", nullptr, 0, 160),
	F(cloud_light, "Cloud brightness", nullptr, .2f, 2),
	F(cloud_speed, "Cloud movement", nullptr, 0, 4),
	F(star_density, "Star density", "Starfield only. 0 hides all stars, 1 shows all.", 0, 1),
	F(star_brightness, "Star brightness", nullptr, 0, 3),
	F(star_twinkle, "Star twinkle", "Set to 0 for steady light.", 0, 1.75f),
	F(star_motion, "Star movement", "Set to 0 to keep stars in place.", 0, 3),
	F(volcano, "Volcano smoke", "How thick; 0: the painted one", 0, 2),
	F(volcano_height, "Its height", nullptr, .3f, 2.5f),
	F(volcano_width, "Its width", nullptr, .4f, 2.5f),
	F(volcano_puffs, "Its puffs", "0: a smooth column; more: billows like cauliflower", 0, 2),
	F(volcano_speed, "Its speed", nullptr, 0, 4),
	F(volcano_wind, "The wind in it", nullptr, 0, 3),
	F(volcano_glow, "Glow of the craters", nullptr, 0, 3),
	I(week, "The sun follows the week", "Morning on day 1, evening on day 7", 0, 1, nullptr),
	F(dof, "Depth of field", nullptr, 0, 2),
};
const int N_OPTS = sizeof OPTS / sizeof *OPTS;

static float get(const Opt& o) { return o.i ? (float)(cfg.*o.i) : cfg.*o.f; }
bool config_set(const char* key, float v)
{
	if (!strcmp(key, "debug")) { cfg.debug = (int)v; return true; }
	for (const Opt& o : OPTS)
		if (o.key && !strcmp(o.key, key)) {
			if (!(v == v)) return false;
			v = std::clamp(v, o.lo, o.hi);
			if (o.i) cfg.*o.i = (int)v; else cfg.*o.f = v;
			return true;
		}
	return false;
}
bool config_shown(const Opt& o) // ray tracing and the upscalers are Windows' alone, and some things are too much for a phone
{
	if (!o.key) {
		for (const Opt* p = &o + 1; p < OPTS + N_OPTS && p->key; p++) if (config_shown(*p)) return true;
		return false;
	}
	auto any = [&](std::initializer_list<const char*> l) { for (const char* k : l) if (!strncmp(o.key, k, strlen(k))) return true; return false; };
#ifdef _WIN32
	constexpr bool helper = true;
#else
	constexpr bool helper = false;
#endif
	return (helper || !any({ "rt", "dlss", "upscaler", "nr_" })) && !(g_mobile && any({ "fog_smoke", "cloud_", "star_", "volcano", "rt", "dlss", "upscaler", "nr_" }));
}
Config config_defaults()
{
	Config c;
	if (g_mobile) c.render_scale = .5f, c.shadows = 1, c.ao = c.contact = c.shafts = 0, c.ground_quality = 0, c.fog_smoke = 0, c.volcano = 0;
	for (const Opt& o : OPTS) if (o.key && !config_shown(o) && (!strcmp(o.key, "rt") || !strncmp(o.key, "dlss", 4))) c.*o.i = 0;
	return c;
}
static std::string ini() { return g_own + "heroes2-3d.ini"; }
void config_load()
{
	cfg = config_defaults();
	FILE* f = fopen(ini().c_str(), "r");
	if (SDL_DisplayMode m; !f && cfg.dlss && !SDL_GetDesktopDisplayMode(0, &m)) cfg.dlss = m.h > 1500 ? 2 : 1; // first start: at 4K the upscaler earns its keep, below that the native picture is sharper
	if (!f) { config_save(); return; }
	char line[256], key[64];
	float v;
	while (fgets(line, sizeof line, f))
		if (sscanf(line, " %63[a-z0-9_] = %f", key, &v) == 2 && !config_set(key, v)) logf("ini: unknown setting %s", key);
	fclose(f);
	const Config def = config_defaults();
	for (const Opt& o : OPTS) if (o.key && !config_shown(o)) { if (o.i) cfg.*o.i = def.*o.i; else cfg.*o.f = def.*o.f; } // (a file from another computer)
}
void config_save()
{
	// Menu and window callbacks can both save. Never truncate the active file.
	static std::mutex saves;
	std::lock_guard<std::mutex> lock(saves);
	const std::string path = ini(), temp = path + ".new";
	FILE* f = fopen(temp.c_str(), "w");
	if (!f) { logf("ini: cannot write %s", temp.c_str()); return; }
	fprintf(f, "; Heroes2 3D: Ctrl+O opens these settings in the game\n");
	for (const Opt& o : OPTS)
		if (!o.key) fprintf(f, "\n; %s\n", o.label);
		else fprintf(f, "%s = %g\n", o.key, get(o));
	const bool written = !ferror(f);
	std::error_code e;
	if (fclose(f) != 0 || !written) {
		logf("ini: write failed, keeping %s", path.c_str());
		std::filesystem::remove(temp, e);
		return;
	}
	// Keep the previous settings beside the INI. A first save has no backup.
	if (std::filesystem::exists(path, e)) std::filesystem::copy_file(path, path + ".bak", std::filesystem::copy_options::overwrite_existing, e);
	if (!e) std::filesystem::rename(temp, path, e);
	if (e) {
		logf("ini: replacement failed (%s), keeping %s", e.message().c_str(), path.c_str());
		std::filesystem::remove(temp, e);
	}
}

void config_preset(int level)
{
	Config& c = cfg;
	c.on = c.battle = c.town = c.clear_text = level > 0;
	c.smooth = c.taa = level > 1;
	c.creature_interp = c.animation_interp = level > 1 ? 3 : 0;
	c.shadows = level > 1 ? 2 : 0;
	c.rt = c.rt_shadows = c.rt_ao = level > 2;
	c.rt_scale = level > 3 ? 1 : .5f;
	c.rt_rays = level > 3 ? 4 : 2;
	c.town_sway = level < 2 ? 0 : level == 2 ? .35f : 1;
	c.town_life = c.town_smoke = level < 2 ? 0 : level == 2 ? .65f : 1;
	c.bloom = level < 2 ? 0 : level == 2 ? .25f : .5f;
	c.haze = level < 2 ? 0 : level == 2 ? .6f : 1.5f;
	c.dof = level > 2 ? .2f : 0;
	c.ground_3d = c.field_3d = level > 1;
	c.ground_quality = level > 2 ? level - 1 : 0;
	const Config def = config_defaults();
	for (const Opt& o : OPTS) if (o.key && o.i && !config_shown(o)) c.*o.i = def.*o.i;
}
}
