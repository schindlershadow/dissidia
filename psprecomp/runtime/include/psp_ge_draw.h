#pragma once
#include "psp_ge_vertex.h"
#include <memory>
#include <vector>
#include <cstdint>
struct GeGrass;   // psp_grass.h

/// Computed GL viewport rectangle (FBO pixels, GL bottom-left origin) and
/// depth range, derived from the PSP viewport scale/offset + depth registers.
struct GeViewportDepth {
    int x, y, w, h;       // glViewport args (FBO pixels)
    float near_z, far_z;  // glDepthRange args, clamped to [0,1]
};

/// Pure math: PSP viewport scale/offset + depth -> GL viewport + depth range, mirroring PPSSPP
/// ConvertViewportAndScissor (1:1, non-supersampled, non-accurate-depth FBO). off_x_raw/off_y_raw are the raw
/// OFFSETX/OFFSETY words (1/16 subpixel, low 16 bits). fb_height is the render-target height in pixels (top-left origin
/// is flipped to GL bottom-left).
GeViewportDepth ge_compute_viewport_depth(
    float vp_x_scale, float vp_y_scale,
    float vp_x_center, float vp_y_center,
    float vp_z_scale, float vp_z_center,
    uint32_t off_x_raw, uint32_t off_y_raw,
    int fb_height);

/// Internal render scale n (PSPRECOMP_RENDER_SCALE, 1..16): every target is
/// 480n x 272n; viewports are multiplied by n. Valid after ge_draw_init().
float ge_draw_render_scale();   // 1, 1.5, 2 ...

/// Widescreen (settings menu "Widescreen", PSPRECOMP_WIDESCREEN=1): the displayed buffers get as wide as the window's
/// shape needs (never narrower than 480 PSP pixels): the 3D scene fills the extra width, the HUD stays centred, a
/// full-screen background or fade is stretched. ge_draw_set_widescreen: call from the render thread or with the game
/// paused. ge_draw_widescreen_width: current buffer width in PSP pixels.
void ge_draw_set_widescreen(bool on);
bool ge_draw_widescreen();
int ge_draw_widescreen_width();
// Called by a game module once per frame while a full-screen 3D view is up (a battle): on a tall window the PSP's
// picture is then centred in the taller buffer instead of at its top (menus), with the 3D scene filling above and
// below.
void ge_draw_note_scene_view();
// The game's 2D HUD on a tall battle window (set once by a game module): a 2D draw entirely in the screen's top
// `top_rows` rows is pinned to the window's top, one entirely in the bottom `bottom_rows` rows to its bottom; the rest
// (lock-on markers) stays centred. The bottom touch controls sit above the bottom `bottom_visible` rows (where the HUD
// has content).
void ge_draw_set_hud_zones(int top_rows, int bottom_rows, int bottom_visible);
// Widescreen in battle (set once by a game module): 2D draws in the HUD zones go to the window's left or right edge by
// their side of x 240. Centred boxes, registered centre pieces and draws `span` px past 240 on both sides stay; glide
// pieces shift in proportion (0 within `dx0` of 240, full from `dx1`).
//
// Fixed-id textures and (`keep_vram`) VRAM textures never move. Only in a battle view while an anchor texture was drawn
// in the last few frames.
void ge_draw_set_hud_sides(int span, int box_min_h, bool keep_vram);
void ge_draw_add_hud_centre_piece(uint64_t id, int u0, int u1, int v0, int v1, int min_row, int max_dx);
void ge_draw_add_hud_glide_piece(uint64_t id, int u0, int u1, int v0, int v1, int dx0, int dx1);
void ge_draw_set_hud_anchor_tex(const uint64_t* ids, int n);
// Textures by content id (ge_texture_id_at: psp_texpack_make_id of the texels, the same in every fight while addresses are not;
// the game module turns ids on with ge_texture_want_ids) whose draws the sides never move: markers that follow a fighter.
void ge_draw_set_hud_fixed_ids(const uint64_t* ids, int n);
// Called by the game module every frame the sides may be moved (the fight running, not paused). Any thread.
void ge_draw_note_hud_sides();
/// VR: parts of the fight HUD by texture content id. Target: stands in the world at the lock-on target (its ring); Fighter: at the nearest fighter (damage
/// numbers). Everything else goes where the game module's marks say (psp_vr::HudPart).
enum class VrHudPart { Target, Fighter };   // Target: replaced by psp_vr::world_marks
void ge_draw_add_vr_hud(VrHudPart part, const uint64_t* ids, int n);
void ge_draw_hud_sides_off();   // at once (the pause menu opened), until the next ge_draw_note_hud_sides
// Restricted sides (an EX Burst: its own prompts and gauges sit in the HUD rows): while on, only draws of the textures (content ids)
// given to ge_draw_set_hud_restrict_ids move; everything else stays centred. Any thread.
void ge_draw_hud_sides_restrict(bool on);
void ge_draw_set_hud_restrict_ids(const uint64_t* ids, int n);
// Draws of the texture with content id `id` that start above row `max_row` go with the top zone too (ultrawide HUD sides only): text that stacks lower.
void ge_draw_add_hud_top_tex(uint64_t id, int max_row);
// Ultrawide HUD sides: a texture (by content id) drawn between the HUD strips within the last `free_frames` frames is
// not HUD and its strip draws stay centred (prompts, popups that follow a fighter; registered ids are exempt); a
// bottom-strip draw starting above row `mid_row` within `mid_dx` px of the middle stays centred.
void ge_draw_set_hud_free(int free_frames, int mid_row, int mid_dx);
// An effect drawn around a HUD element (rays from a Bravery number): its draws share a corner, the point they radiate from; they
// take that point's side, and are HUD only while it is in the bottom strip.
void ge_draw_add_hud_anchored_tex(uint64_t id);
// Settings > Display > Spread HUD (settings.ini wide_hud, PSPRECOMP_WIDE_HUD=0|1, default on): whether the above is applied.
void ge_draw_set_wide_hud(bool on);
bool ge_draw_wide_hud();
// Spread HUD mode (settings.ini wide_hud): 0 off, 1 everything spread, 2 the HP bars (the bottom strip: portraits, bars, Bravery)
// stay in the middle and only the top strip spreads. PSPRECOMP_WIDE_HUD=0|1|2.
int ge_draw_wide_hud_mode();
void ge_draw_set_wide_hud_mode(int mode);
// How far the sides go, percent of the way from the middle to the window's edges (10..100, 100 = the edges; settings.ini
// wide_hud_amount, PSPRECOMP_WIDE_HUD_AMOUNT).
int ge_draw_wide_hud_amount();
void ge_draw_set_wide_hud_amount(int percent);
int ge_draw_hud_bottom_rows();   // the room kept for the HUD under the touch controls, PSP rows (0 = none)
// Textures (tex_addr & 0xFFFFFF) whose 2D draws are never pinned: markers that follow a fighter (the lock-on ring) stay on the picture.
void ge_draw_set_hud_fixed_tex(const uint32_t* addrs, int n);
// Other triangles for a stage draw while surface relief is on (round corners, gear teeth), and the grass on it, from the game module. Render thread. Picture only: the
// screen, the ray-traced scene and the reflection mask use them; the game's memory never changes.
struct GeStageMesh { std::vector<GeGpuVertex> v; std::vector<uint32_t> idx; std::vector<uint8_t> moved; std::shared_ptr<const GeGrass> grass; uint32_t id = 0; bool plain = false, own = false, hidden = false; mutable uint32_t store = 0, at = 0, iat = 0, seen = 0; mutable bool boxed = false; mutable float lo[3], hi[3]; };   // v: each vertex once, in the draw's own numbers; idx: the triangles; own: the shape is the game's; hidden: not drawn, `grass` shows it (the ray-traced scene and the reflections have it); moved: 1 = a vertex the model does not have there (MX 2 paints it); grass: blades drawn after it, may be null (screen only); id: another mesh, another id; plain: its shape is real, no painted relief is laid over it; store, at, seen: the render thread's note of where the graphics card has it; boxed, lo, hi: its note of the box round v
struct GeStageMeshes {
    // `shape`: the draw's vertices (where they are and what they hold), `world`: its matrix (12 numbers, the GE's order). nullptr: draw it as it is
    const GeStageMesh* (*find)(uint64_t shape, const float* world, bool* known);
    // a draw `find` did not know, decoded; solid: opaque and not a cut-out; picture coordinate = uv * uvxf[0..1] + uvxf[2..3]
    void (*add)(uint64_t shape, const float* world, uint64_t tex, bool solid, const GeGpuVertex* v, int n, bool strip, const float* uvxf);
    void (*next)();    // once per picture: only here may what `find` gives change
    void (*clear)();   // another stage: every mesh is gone
    // a texture's pixels as they are uploaded (the pack's or the game's, RGBA, top row first). rgba null: only asks whether the module wants
    // this texture's. Render thread, so it must be quick. May be null.
    bool (*picture)(uint64_t tex, const uint8_t* rgba, int w, int h);
};
void ge_draw_set_stage_meshes(const GeStageMeshes* m);
bool ge_draw_stage_picture(uint64_t tex, const uint8_t* rgba, int w, int h);   // GeStageMeshes::picture of the module, false without one
// The world position (feet) of the target the lock-on ring is on, for gameplay frame `gen` (the interpolation tag's
// gen): newest `cur` and the frame before `prev` (null: unknown); cur null = the target has no usable position: the
// ring gets no offset.
void ge_draw_set_follow_world(uint32_t gen, const float* prev, const float cur[3]);
void ge_draw_set_hud_fixed_tex_hash(const uint64_t* hashes, int n, const uint8_t* rdram);   // the same by content (FNV-1a of the first 256 bytes of the texture's memory): the address moves between builds
// Untextured draws that never become an effect light (FX lights, docs/VULKAN_PORT.md): {vertex type, primitive, vertex count},
// up to 8 (the 3D lock-on ring)
void ge_draw_set_fx_light_skip_draws(const uint32_t (*sig)[3], int n);
void ge_draw_set_hud_follow_scale(float k);   // 2D follow marks: move their centre about the screen centre by k (FOV change on the game side); 1 = off
// Test harnesses: 0 draw as usual, 1 rasterizer discard, 2 skip the draw calls (lists are still processed). Applied at the next present.
void ge_draw_request_no_raster(int mode);

/// Frame interpolation (a game that runs its logic at 30 Hz and re-issues its frame on the frames in between).
/// Frame interpolation tag, set by the game thread before a frame's lists are enqueued. gen: gameplay frame shown;
/// phase: how far past it, in gameplay frames (-1 off); record: this is the gameplay frame itself; seq numbers frames.
/// 3D matrices are blended between the last two gameplay frames (PSPRECOMP_INTERP=1, default), projected ahead (=2), or
/// off (=0). Unmatched draws and cuts stay as issued.
struct GeInterpTag { uint32_t gen = 0, seq = 0; float phase = -1.0f; bool record = false; };
void ge_interp_set_frame(const GeInterpTag& tag);
void ge_draw_note_rollback();   // rollback netcode: a re-simulation just ran; the next few presents are checked (a frame that lost most of its 3D draws is not shown, the previous one stays)
/// A marker of the game's in the world at pos (null: none), facing the camera, drawn over the scene in place of the 2D pieces with the textures `replaces` names. seq: GeInterpTag::seq of the list it belongs to.
void ge_draw_set_lock_ring(const float* pos, uint32_t seq);
struct GeRingVertex { float x, y; uint8_t rgba[4]; };
struct GeRingLook { std::vector<GeRingVertex> mesh; float radius = 1.f, min_per_depth = 0.f; std::vector<uint64_t> replaces; };   // mesh: triangles, 1 = radius (world units), never under min_per_depth x its distance; replaces: content ids
void ge_draw_set_lock_ring_look(GeRingLook look);             // set once, at the install: the game has such a marker
bool ge_draw_has_lock_ring();                                 // ... so the settings show the row
bool ge_draw_lock_ring();                                     // PSPRECOMP_LOCK_RING / settings 'lock_ring' (default on)
void ge_draw_enable_lock_ring(bool on);
GeInterpTag ge_interp_current_tag();                // render queue: the tag a list gets at enqueue
void ge_interp_list_tag(const GeInterpTag& tag);    // render thread: the tag of the list about to be processed
// Height (PSP rows) of the displayed buffers: 272, or more on a tall window. The settings screen draws a canvas that tall; an overlay
// canvas taller than 480:272 is drawn over the whole picture instead of the PSP's band.
int ge_draw_tall_rows();

/// Change the render scale live (settings menu): resizes every render target,
/// keeping its picture. Main (GL) thread, game paused. False if refused.
bool ge_draw_set_render_scale(float n);
float ge_draw_chosen_scale();          // the last scale set that way; the live one (ge_draw_render_scale) is lower while dynamic resolution holds the frame rate
/// Dynamic resolution (psp_dynres.h), main thread, call every tick: hold this frame rate by lowering the live scale, switched right
/// after a shown frame. 0 = off (back to the chosen scale), < 0 = keep the scale and do not measure (game paused).
void ge_draw_dynamic_scale(float fps);

/// Settings menu, Debug page (main/GL thread, game paused; not saved).
/// GPU sync mode, as PSPRECOMP_GE_SYNC: 0 off, 1 glFinish per batch, 2 per
/// display list, 3 per present, 4 glFlush per batch.
int ge_draw_sync_mode();
void ge_draw_set_sync_mode(int mode);

/// Glow debugging (settings menu, Debug page), to find what makes ghosts around bright objects. The fb prefilter
/// softens the game's in-place glow passes at render scale > 1; the snapshot lets such a pass read the buffer it draws
/// into (off: the memory path). Both default on and can be flipped live.
bool ge_draw_fb_prefilter();
void ge_draw_set_fb_prefilter(bool on);
bool ge_draw_fb_snapshot();
void ge_draw_set_fb_snapshot(bool on);
bool ge_draw_bloom();             // PSPRECOMP_BLOOM / settings 'bloom' (default off): the game's glow add-back strips
void ge_draw_set_bloom(bool on);
/// Vertex upload mode in use: 1 map, 0 sub (PSPRECOMP_GE_RING; changes at launch).
int ge_draw_ring_mode();
/// FX shader overrides: available = a manifest with usable entries was loaded
/// at start (PSPRECOMP_FX_SHADERS=0 or no manifest -> false). The live switch
/// only bypasses them; turning them back on needs no reload.
bool ge_draw_fx_available();
bool ge_draw_fx_shaders();
void ge_draw_set_fx_shaders(bool on);
/// Simple fps counter: just the frames-per-second number, white and partly transparent, in the top-right
/// corner (PSPRECOMP_FPS_COUNTER=1 turns it on at start).
bool ge_draw_fps_counter();
/// Ping to the other players next to the fps number, while in an online group (Network page "Show Ping", off by default).
bool ge_draw_ping_overlay();
void ge_draw_set_ping_overlay(bool on);
void ge_draw_set_fps_counter(bool on);
/// A game module's own 2D overlay: an RGBA canvas (bytes R, G, B, A; row 0 = top) of w x h pixels, alpha-blended over
/// the picture (the middle 480-pixel-wide area when widescreen) each present. An unchanged canvas costs nothing; call
/// again to update it; null / 0 size removes it. Thread safe.
void ge_draw_set_game_overlay(const uint32_t* rgba, int w, int h);
/// A second overlay canvas, independent of the game overlay and drawn over the toast (full-screen effects): straight-alpha RGBA, row 0 = top, any size
/// (stretched over the 480x272 picture area). Empty / nullptr removes it.
void ge_draw_set_fx_overlay(const uint32_t* rgba, int w, int h);
/// Performance overlay (debugging): frames per second, average / worst frame time, presents per second, render
/// scale and process memory, in the top-left corner (PSPRECOMP_PERF_HUD=1 turns it on at start).
bool ge_draw_perf_overlay();
void ge_draw_set_perf_overlay(bool on);
/// Whether the game is in gameplay (a battle) right now: the overlay's average / 1% low frame rates count only those frames and restart
/// when gameplay begins again. Call it every frame; a game that never calls it has every frame counted.
void ge_draw_perf_set_gameplay(bool on);
bool ge_draw_perf_gameplay();

/// A short message over the picture, top centre, for `ms` milliseconds (a new call replaces the old
/// message). Any thread. Used for "frame rate set to 30 fps" when a multiplayer group agrees on one.
void ge_draw_toast_deferred(const char* text, int ms, int y_px = 10);   // the same, but the time starts at the first present (for a message queued at start-up)
void ge_draw_toast(const char* text, int ms, int y_px = 10);   // y_px: distance of the box from the top of the picture, in PSP pixels (272 high); negative: from the bottom edge

/// A bright frame around the picture (3% thick on every side, colour 0xRRGGBB) for `ms` milliseconds; a new call replaces the old one.
/// Any thread. Debug aid (the game module's timing helpers).
void ge_draw_flash(uint32_t rgb, int ms);
// Online status icons, top-right: 0 = lag spike ("LAG"), 1 = input delay on ("DELAY"); shown for `ms` from now (refresh
// to keep one on). Both can show at once. event = it happened just now: the icon flashes red.
void ge_draw_net_icon(int which, int ms, bool event = false);
void ge_draw_net_icon_blame(int which, const char* who);   // the name under icon `which` (who causes it; "YOU" = this machine), nullptr = none

/// View blocker fade: while `active`, static (not skinned) scenery between the camera and `target` (world space, the
/// player's chest) fades to see-through, like the game's own wall fade, which follows only the game's eye and so misses
/// a camera we move. Call once per camera update (game thread).
bool ge_draw_last_view_proj(float view[12], float proj[16]);   // view (4x3) and projection (4x4) of the last completed main scene (column-major, GE layout)
// (the projection is the one drawn: on a widescreen picture it is already widened (aspect ge_draw_widescreen_width() / 272), so projected x spans the
//  whole picture width, not the centred 480; at a camera cut it can be one frame old.)
bool ge_draw_last_view_proj_tag(uint32_t* gen, float* phase);   // the frame-interpolation tag (gen, phase; -1 = none) of the display list that view / projection came from (any thread)
void ge_draw_last_eye(float eye[3], float fwd[3]);   // debug: eye and view direction of the last depth-tested 3D draw
void ge_draw_set_view_blocker(bool active, const float target[3], const float eye[3]);   // eye: the game camera's eye this update; only draws made from that view fade
// Camera collision against the stage geometry the main view has drawn (static, non-skinned, depth-writing, cached in
// world space per stage): ask for the segment from -> to (game thread). The answer (fraction before the first hit, 1 =
// clear) comes from the render thread a frame later; returns the latest answer and the id of its request.
void ge_draw_camera_probe_request(const float from[3], const float to[3], uint32_t id);
float ge_draw_camera_probe_result(uint32_t* id);
/// The stage's walls cut at height y, seen from above (a mini map): x0, z0, x1, z1 per piece, from the geometry the main view has drawn. Ask again every frame; the answer is
/// a little later, and `serial` changes with it. Null: nothing yet.
std::shared_ptr<const std::vector<float>> ge_draw_stage_outline(float y, uint32_t* serial);

/// Game layer: a translucent RGBA image (straight alpha, row 0 = top) a game module draws over the PSP's 480x272 area
/// (w x h = 480*s x 272*s), under dialogs, menus and touch controls. The image is copied and shown until cleared, or
/// for 0.15 s after the last call. Any thread.
void ge_draw_set_game_layer(const uint32_t* rgba, int w, int h);
/// As above, when the image is the previous one (same buffer, serial unchanged) except in rows with rows[y] != 0 (h
/// entries); other rows are not compared. rows == nullptr: every row is compared. Ignored (all rows taken) when the
/// held image has another shape.
void ge_draw_set_game_layer_rows(const uint32_t* rgba, int w, int h, const uint8_t* rows);
/// As above, per row AND column zone (the HUD's left and right panels share rows but not columns): a row is cut into kGeLayerZones vertical strips
/// of ge_layer_zone_w(w) pixels; zones[y] has bit z set when strip z of row y may differ from the held image; the other strips are not compared.
/// zones == nullptr: everything is compared.
constexpr int kGeLayerZones = 16;
inline int ge_layer_zone_w(int w) { return (w + kGeLayerZones - 1) / kGeLayerZones; }
void ge_draw_set_game_layer_zones(const uint32_t* rgba, int w, int h, const uint16_t* zones);
void ge_draw_clear_game_layer();
/// The next ge_draw_set_game_layer stays shown this many ms without a newer one (default 150).
void ge_draw_set_game_layer_ttl(int ms);
/// Counts every set / clear of the layer; a module that caches its own image compares it to know the layer is still its own.
uint64_t ge_draw_game_layer_serial();
/// Keeps the layer shown as it is for another ttl (the one set by ge_draw_set_game_layer_ttl, else 150 ms) without a new image (no upload).
/// False when no layer is held (it expired or was cleared): publish again.
bool ge_draw_game_layer_touch();
/// Parts of the game's own picture redrawn elsewhere under the game layer from this frame's pixels (e.g. a neighbouring
/// row's underline for an added menu row). Rectangles in PSP units (480x272, y down); a different destination size
/// stretches. Opaque. Kept with the layer image; set them before ge_draw_set_game_layer.
struct GeLayerCopy { float sx0, sy0, sx1, sy1, dx0, dy0, dx1, dy1; };
void ge_draw_set_game_layer_copies(const GeLayerCopy* c, int n);
/// Game layer from sprites, composited on the GPU so a frame with little change uploads little. A sprite is a small
/// RGBA image (straight alpha, row 0 = top) kept under `id` until dropped; a frame places sprites at (x, y) of a w x h
/// layer, drawn in order. Shown, timed out and cleared like ge_draw_set_game_layer. Any thread.
struct GeLayerQuad { uint64_t id; int x, y; };   // id 0: not a sprite but the triangles x .. x + y - 1 of `mesh`
struct GeLayerVertex { float x, y; uint8_t rgba[4]; };   // layer pixels, straight alpha: for what moves or bends every frame (a sprite of it would be a new texture each time)
void ge_draw_layer_sprite_add(uint64_t id, int w, int h, const uint32_t* rgba);
void ge_draw_layer_sprite_drop(uint64_t id);
void ge_draw_set_game_layer_sprites(int w, int h, const GeLayerQuad* q, int n, const GeLayerVertex* mesh = nullptr, int nmesh = 0);

/// Present the last frame with the dialog/menu overlay now (game paused).
/// Main (GL) thread.
void ge_draw_present_overlay_now();
void ge_draw_splash_tick();   // main loop: keeps the start-up splash moving while the game loads
/// Where the 480x272 overlay was last drawn, as fractions (0..1) of the window: lets the settings menu map a pointer to its canvas.
void ge_draw_overlay_rect(float* fx0, float* fy0, float* fx1, float* fy1);

/// Initialize the GE draw infrastructure: FBO, VAO/VBO, shader.
/// Must be called after SDL/GL init and after ge_init()/ge_texture_init().
void ge_draw_init();

/// Shutdown the GE draw infrastructure.
void ge_draw_shutdown();

/// Called at start of display list processing (bind FBO, etc.)
void ge_draw_begin_list();

/// Called at end of display list processing.
void ge_draw_end_list();

/// Bind the GL FBO for the guest framebuffer address fb_addr_raw (FRAMEBUFPTR or sceDisplaySetFrameBuf), creating it in
/// the generic per-address pool if needed. key==0 keeps the current target. Render (GL) thread.
void ge_draw_select_target(uint32_t fb_addr_raw);
void ge_draw_note_framebufptr();   // a GE_CMD_FRAMEBUFPTR was decoded (key 0 is now real)

/// Colour texture of the pool target whose normalised VRAM key matches (0 if
/// none, or if it is the current render target). w/h receive the target's
/// pixel size, 480*n x 272*n for render scale n.
unsigned int ge_draw_find_target_texture(uint32_t key, int* w, int* h);

/// Mark the front buffer dirty (a list was processed) for the liveness net.
void ge_draw_mark_dirty();

/// Liveness net: if content is dirty and no real page-flip happened within
/// PSPRECOMP_PRESENT_STALE_MS (default 100ms), present the front buffer once.
/// MUST be called from the main (GL) thread — wired into psp_event_loop.
void ge_draw_present_if_stale(uint8_t* rdram);

/// Full draw pipeline for a GE PRIM command:
/// decode vertices -> transform -> upload VBO -> set GL state -> draw.
void ge_draw_prim(
    uint8_t* rdram,
    int prim_type,
    int count
);

/// Present the FBO to the SDL2 window via glBlitFramebuffer.
/// Does NOT read rdram for pixel data (FBO blit only).
void ge_present_frame(
    uint8_t* rdram,
    uint32_t fb_addr,
    uint32_t fb_stride,
    uint32_t fb_format
);

/// Snapshot the GE draw counters (issue #35 debug socket I command).
/// Lock-free racy reads of the draw-thread counters -- values may be a
/// few prims stale, which is fine for diagnostics. Any pointer may be null.
void ge_draw_get_stats(
    uint32_t* frames,
    int* prims_total,
    int* real_nonsprite,
    int* sprite_nonclear,
    int* clears
);

/// On-demand screenshot (debug socket S command). Callable from any thread: posts a capture request and blocks until
/// the render thread services it or timeout_ms elapses. Returns true once the TGA file has been written. Never touches
/// GL itself.
bool ge_draw_capture_screenshot(const char* path, int timeout_ms);

/// Debug socket V command: capture the whole window (drawable size, with
/// letterbox bars) as a TGA. Same blocking contract as the screenshot call.
bool ge_draw_capture_window(const char* path, int timeout_ms);
/// Debug socket REC / test script rec: write the next n presented frames into dir (returns at once).
void ge_draw_record_frames(int n, const char* dir);

/// Render-thread side of ge_draw_capture_screenshot: if a capture request
/// is pending, read the FBO and write the TGA. MUST be called from the
/// main (GL) thread -- wired into psp_event_loop next to
/// render_queue_process().
void ge_draw_service_screenshot_request();

/// Submit the pending batched draw, if any. Must be called (render thread)
/// before anything that depends on the draws having reached GL: display-list
/// exit / stall, render-target switches, clears, present, block transfers and
/// guest callbacks that may rewrite texture memory.
void ge_draw_flush();
void ge_draw_list_end();   // flush + optional per-list GPU sync (PSPRECOMP_GE_SYNC=2)
