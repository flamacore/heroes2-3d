/* h3rt: what ddraw.dll (32-bit OpenGL, in Heroes of Might and Magic III) and h3rt.exe (64-bit D3D12: NVIDIA NGX, DXR)
 * share. Same design as d2rt (D2GL HD-2D), with real 3D geometry instead of a height grid.
 *
 * DLSS (NGX) is 64-bit only and the game is 32-bit, so DLSS and ray tracing run in a helper process on the same GPU.
 * The helper creates the images as shared D3D12 resources plus one shared fence and duplicates their NT handles into
 * the game, which imports them into OpenGL (EXT_memory_object_win32 / EXT_semaphore_win32): pictures stay on the GPU.
 *
 * Request N (lockstep, one at a time): the game fills the inputs, signals the fence to 2N-1, writes slot N%4, bumps
 * `submitted` and sets the "go" event. The helper queues a GPU wait for 2N-1, its work and a signal of 2N, then writes
 * `acked` and sets the "ack" event. Only then does the game queue its GPU wait for 2N and read the outputs.
 * Two kinds of request per frame: H3RT_TRACE (ray tracing, before the lighting pass; the frame's triangles are in this
 * shared memory) and H3RT_PRESENT (DLSS or FSR, on the tone-mapped world).
 *
 * Images: inputs are shared buffers the game reads its pictures into (OpenGL writes to shared textures don't reach
 * D3D12), outputs shared textures the helper writes. Rows upright (top row first). Shared memory: Local\H3RT_<pid>.
 *
 * MIT licence. */
#pragma once
#include <stdint.h>

#define H3RT_MAGIC 0x54525343u // "H3RT"
#define H3RT_VERSION 5
#define H3RT_SLOTS 4
#define H3RT_MAX_TRIS 262144
#define H3RT_MAX_PICS 8192 // different sprites in a frame
#define H3RT_MASK_W 64 // a sprite's outline: 64 x 64 bits, row 0 at the bottom
#define H3RT_MASK_H 64
#define H3RT_THUMB_W 8 // and its colours, small (reflections, bounced light)
#define H3RT_THUMB_H 16

enum {
	// inputs (buffers)
	H3RT_COLOR,  // RGBA8   render size: the tone-mapped world, before anti-aliasing
	H3RT_DEPTH,  // R32F    render size: 0 near .. 1 far
	H3RT_MOTION, // RG16F   render size: render px from this pixel to where it was last frame (y down), jitter removed
	H3RT_GEOM,   // RGBA32F fx size: view-space normal xyz times (1 + how far a sprite must look past itself), view depth w (0: nothing there)
	H3RT_ALBEDO, // RGBA8   fx size: surface colour, a: surface class / 9 (hd.h DrawClass)
	H3RT_INPUTS,
	// outputs (textures)
	H3RT_OUT = H3RT_INPUTS, // RGBA8 output size: DLSS or FSR result
	H3RT_SUN,                // RGBA8 fx size: r sun visibility
	H3RT_GI,                 // RGBA16F fx size: rgb bounced sunlight, a ambient occlusion
	H3RT_REFL,               // RGBA16F fx size: rgb reflected light (geometry or sky), a how much of it is geometry
	H3RT_IMAGES
};
static const uint8_t H3RT_BPP[H3RT_IMAGES] = { 4, 4, 4, 16, 4, 4, 4, 8, 8 };
static const uint8_t H3RT_IS_FX[H3RT_IMAGES] = { 0, 0, 0, 1, 1, 0, 1, 1, 1 };
#define H3RT_PITCH(w, bpp) ((((uint32_t)(w)) * (uint32_t)(bpp) + 255u) & ~255u) // input buffer row bytes

enum { // status bits from the helper
	H3RT_OK_DEVICE = 1, // D3D12 device on the game's GPU
	H3RT_OK_DLSS = 2,   // DLSS Super Resolution available (nvngx_dlss.dll)
	H3RT_OK_DLSS5 = 4,  // DLSS 5 model loaded (nvngx_dlssnr.dll, unofficial)
	H3RT_OK_RT = 8,     // DXR inline ray queries available
	H3RT_OK_FSR = 16,   // AMD FSR available (amd_fidelityfx_loader_dx12.dll, amd_fidelityfx_upscaler_dx12.dll)
	H3RT_NO_DLSS5 = 32, // DLSS would run, but DLSS 5's file is missing or doesn't work: the menu's button can add one
	H3RT_DEAD = 0x80000000u,
};

enum { H3RT_PRESENT, H3RT_TRACE };

// triangle info bits (geometry.info)
#define H3RT_CARD 0x80000000u  // a sprite: tested against its outline
#define H3RT_HALF 0x40000000u  // second triangle of the card (bl, tr, tl); first is (bl, br, tr)
// (a card is a piece of its sprite: its colour holds which one: column, row, of how many columns, rows: 8 bits each)
#define H3RT_INDEX 0xffffu     // picture (mask, thumb)

typedef struct {
	float proj[4];      // cx, cy, fx, fy: screen = (cx + fx x / z, cy - fy y / z), game px
	float game[2];      // game size (px)
	float render[2];    // render size (px), for the motion vectors
	float sun[4];       // view-space direction toward the sun, w strength
	float sun_color[4]; // rgb, w angular radius (radians)
	float rays[4];      // toward the sun from the point p, for shadows: xyz + w p (not normalized)
	uint32_t effects;   // bits: 1 sun shadows, 2 AO, 4 GI, 8 reflections
	float ao_radius;    // game units
	float gi_reach;     // game units
	float refl_length;  // game units
	int32_t ao_rays, gi_rays, shadow_rays;
	float temporal;     // weight of each new frame (1: no history)
	uint32_t world_tris, card_tris; // triangles in geometry: [0, world) opaque world, [world, world + card) cards
	uint32_t pics;        // masks and thumbs in geometry
	float up[4];          // view-space world up
	float sky_horizon[4]; // the level's sky (rgb): what reflections that hit nothing see
	float sky_zenith[4];
} H3rtTrace;

typedef struct {
	uint32_t frame;
	uint32_t kind;          // H3RT_PRESENT or H3RT_TRACE
	uint32_t width, height; // images of this request (render or effects size)
	uint32_t reset;         // history invalid (camera jumped)
	// H3RT_PRESENT
	float jitter[2];        // render px the projection moved this frame (x right, y down)
	uint32_t dlss;          // 0 off, 1 DLSS, 2 FSR (upscales from the render size to the output size)
	uint32_t dlss5;         // 1: run the DLSS 5 model on the result
	float nr[9];            // DLSS 5: strength, colour, guard, style, preset, intensity, structure, tone, resolution %
	float fov_y, dt_ms;     // FSR: vertical field of view (radians), time since the last frame
	// H3RT_TRACE
	H3rtTrace rt;
} H3rtFrame;

typedef struct { // this frame's triangles in view space (x right, y up, z forward, game units), written with the trace
	float pos[H3RT_MAX_TRIS * 9];          // 3 vertices per triangle
	uint32_t color[H3RT_MAX_TRIS];         // RGBA8 surface colour (r in the low byte)
	uint32_t info[H3RT_MAX_TRIS];          // H3RT_CARD | H3RT_HALF | card index
	uint32_t mask[H3RT_MAX_PICS][H3RT_MASK_W * H3RT_MASK_H / 32];
	uint32_t thumb[H3RT_MAX_PICS][H3RT_THUMB_W * H3RT_THUMB_H]; // RGBA8
} H3rtGeometry;

typedef struct {
	uint32_t magic, version;
	uint32_t game_pid;
	uint32_t luid_low, luid_high; // the game's GPU (OpenGL DEVICE_LUID)
	volatile uint32_t quit;      // game -> helper: exit now

	volatile uint32_t req_gen, req_w, req_h, req_out_w, req_out_h, req_fx_w, req_fx_h; // game asks for images of these sizes
	volatile uint32_t ready_gen;            // helper made them
	uint64_t image_bytes[H3RT_IMAGES];     // allocation sizes, for the OpenGL import
	uint64_t handle[H3RT_IMAGES + 1];      // the images, then the fence: NT handles in the game process (it closes them)

	volatile uint32_t get;    // game -> helper: get DLSS (1) or FSR (2) from its maker, or ask the player for DLSS 5's file (3); the helper sets it back to 0
	volatile uint32_t status; // H3RT_OK_* bits
	char message[256];        // one line for the menu

	volatile uint32_t dlss_done; // the last present: the output is there
	volatile uint32_t submitted, acked;
	H3rtFrame slot[H3RT_SLOTS];
	H3rtGeometry geo;
} H3rtShared;
