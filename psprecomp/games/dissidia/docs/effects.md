# Dissidia 012: how the game draws effects

The rules the game's effect code follows, read from the recompiled EBOOT on 24 Oct 2026. Move Studio's renderer (`studio/fx.js`) implements them. The six research notes with addresses and evidence are in [archive/fx-components/](archive/fx-components/README.md). This page supersedes the early FEP notes in [formats.md](formats.md) where they disagree.

## The pieces of an effect
- **FEPA record** (260 B): where an effect plays. Offset (metres), rotation (degrees), scale, FEP name index, lifetime (+0x30, frames; the 0x0219 event's second argument replaces it), start delay (+0x74), follow time (+0x78), attach bits (+0x7C), model, bone and motion names.
  - Attached when the model name is set: the effect follows the bone every frame. Attach bit 0x1 = place once, 0x2 = rotation from the character root, 0x4 = position from the root, 0x8 = keep the bone's scale.
  - Records without a model name are placed by whoever plays them: the hit point, the projectile, the character's position.
  - Target (+0x70) picks what an attached record sits on: 0 = the named bone of the character's model (a bone named `root` is the animated pelvis, not the floor under the character: Cloud's aura is on `root`, 1 m down; in an EX Burst that bone is up to 14 m away from the character's matrix, and effects put on the matrix are off screen); 1 = the character's own world matrix (its root, where root motion has carried it): the bone name is ignored (FUN_088A82D8 → owner vmethod +16 = FUN_0881476C → the char+1208 object, whose root and bone queries both return char+0); 4 = the camera (global object 0x09B4D440; read from the 24 records that use it, all at negative Z and mostly named GAMEN "screen" or BG, and seen on screen with Feral Chaos' EX_NOIZE): the piece is stuck to the screen and the bone name is ignored. Vaan's spell circles name `camera2_include`, a bone his HP animations move against the root travel, but use target 1, so they sit in front of him.
  - Motion-bound records: when a fighter starts a motion (FUN_0883C2E8 stores it at char+1316, then FUN_088A98B4 → FUN_088A9E90 → FUN_088AA844), every record of its model whose motion name (+0xC8) is that motion and whose attach bits lack 0x80 plays from the motion's first tick, with its own start delay. No event is needed: Vaan's QUAKE / WATER / INFERNO / AERO squares and shots, Garland's FIRE_EISYO chants and most EX Burst pieces play this way. A record that an event also names plays twice (Bartz's WEP_APPEAR at frame 0).
  - Motion names must be unique per model. Two animations with one name (a copied move whose source animation has the same name as another copy, e.g. Bartz's D1 Goblin Punch ground and air, both `_705A_d1b`) share the effects of the first: the second plays none of them. Rename one (same length, in every costume model) and clone its FEPA records with the new name at +0xC8 (`fep.Fepa`); `d1_moves.py bind_effects_to_copies` does this.
  - `moveset/*/effects.json` is a note written at unpack time and is not packed: edit the FEPA section (`sections/05_effe_4.bin`) to change which motion an effect plays on.
- **Body**: the spawn schedule (which nodes start at which frame), a length, and how it ends.
  - `a` bit 0x2 = keeps playing until stopped (at `c`, by its lifetime, or when the projectile ends).
  - Stopping (`d`): 0 = fade out over 30 frames, 1 = over 15, 2 = vanish, 3 = loops stop and the pieces play out.
  - A motion-bound record with attach bit 0x100 is stopped when the character's motion changes (every held body of this kind has the bit); then the body's own ending applies.
  - Draw order inside one character is start order: a piece that starts later covers an earlier one (most write no depth).
- **Node** (one piece): a length, a kind (byte 11), a loop window (h12..h14, flag 0x2) and tracks.
- **Track**: one component (the channel id), its keyframe segments, and a list of the other tracks it reads (colour, the transform, a history).
- **Segment**: a component's parameter block from one frame on. Curves run `value + rate·t + acc·t²/2` from the segment start and keep going past its length until the next segment; they don't clamp.

- Kind 6 = the piece stays where it was born (the effect may fly on); kind 1 = it follows the effect.
- Channel 18's rate is in game updates of 30 a second and comes out about 3 times slower than its number says: ask for a third.
- An alpha-blended piece at full strength writes depth over its whole square and hides what is drawn after it there: `ntmod/effect_maker.py` stops at 0.98.
- An effect that flies or strikes looks along its own +z.
- All effect files of a fight share a pool of 13.6 MB (largest free piece about 9.3 MB).

## Units and space
- 1 effect frame = 1 game tick (60 per second). World units are metres.
- Positions are metres; scale channels are percent (×0.01).
- Effect space has Y and Z flipped against the game: channel 14 builds the piece's matrix as `T(x,−y,−z)·R(rx,−ry,−rz)·S(s)`, rotation order XYZ by default.
- Channel 14 also picks the facing (byte 1): 0 = world, 1 = facing the camera (keeps the effect's scale, drops its rotation), 2 = upright and turned to the camera.
- Flipbooks draw at a 0.1 basis scale; meshes at their resource's scale (1.0).
- A projectile's size (bullet +0xB8) scales its effect: the drawn scale is the effect record's scale × that size, set again every tick. Effects placed once use it too. [read in the code, not run]

## Colour and blending
- The GE draws effects lit: ambient = the node's colour (128 = 1.0), material = the vertex colour or the flipbook part's tint. FRAGMENT_2X doubles the textured colour, and the blend factors use twice the alpha. These doublings cancel the 128 = 1.0 convention.
- Each mesh material and each flipbook part carries a GE blend word: `0x000A0600` additive, `0x00070600` alpha blend, `0x000A0602` subtract. Trails and screen effects pick 0 alpha / 1 add / 2 subtract with a byte.
- Effects rely on the framebuffer clipping at 255 after every draw. Terra's Meltdown (action 1496) and Holy (1074) stack additive sprites to 5-12x white (measured), then alpha-blend (`SRC_ALPHA, 1 - SRC_ALPHA`) smoke and later sprites over the clipped result. In a renderer that keeps values above white, those blends show other colours than the PSP: over a hidden 4.0, 50% smoke leaves white where the PSP shows grey, and white cores turn orange or blue. Clip per draw, and collect light for HDR separately ([GRAPHICS.md](../../../docs/GRAPHICS.md) "Highlight layer").
- No depth writes, except mesh materials without flag 0x4 (and opaque alpha-blended ones). Flag 0x8 culls back faces. Many pieces add a depth-only bias toward the camera (0.8 m is common).

## Components
| channel | what it does |
|---|---|
| 1–9 | position / rotation / scale: constant, linear, quadratic |
| 15–17 | colour RGBA, clamped to 0..255 every frame |
| 14 | builds the piece's matrix and facing |
| 10 | flipbook: the clip at time × speed; every part of that clip's sequence is drawn at once; one-shot flipbooks vanish at the end |
| 11 | mesh: every group (scale and offset, its own texture cell) and every prim with its own material |
| 20 | mesh with a scrolling texture offset |
| 21 | particle emitter: a ring buffer of up to `maxP` particles; box / cone / ring / mesh-vertex spawn shapes; speed along the shape, a second force (gravity, rising), size, spin, colour, fade; each particle is a camera-facing flipbook |
| 18, 151 | start other nodes of the body: 18 at a rate, 151 in a burst at each segment |
| 22–25, 31–34, 39 | random offsets added once to another track's start value, rate or acceleration |
| 19, 29 | gravity; turn along the velocity |
| 61 + 62 | flicker / pulse envelope multiplied into the colour |
| 106 + 105 | weapon trail: two points on the blade sampled every frame (4–15 samples), tapered to a point at the oldest, coloured newest → oldest, textured, drawn as a cubic B-spline ribbon |
| 107 | flat colour flash over the screen |
| 109 + 110 / 111 | zoom / rotation blur: the frame redrawn magnified (or turned) about the hit point |
| 101 | shockwave ring sampling the frame |
| 100, 102, 103, 95 | spark streaks, line sparks, rays, points |

Not used by any retail effect: 30, 53–57, 63, 78, 108, 119.

## Making effects and binding them to motions
`tools/ntmod/effect_maker.py` adds effects, cards, meshes, pictures and weapon trails to a fighter's own package, and binds them to motions.
- A bound effect (FEPA record) plays only when the motion name at +0xC8 is the name inside the GMO motion and the model name at +0x88 has the first 8 letters of the fighter's model. A fighter made from another one's moveset must rename both (`Maker.belong`), or none of the effects tied to motions shows.
- A package holds at most 128 effects (7 bits of the id); an effect may have at least 100 pieces. `Maker.reuse` gives new effects the places of those that only play on motions the fighter no longer has.
- **Size**: a retail pack has 0.8 to 1.5 MB, a fighter's with NT lights 4 to 5 MB. `Maker.to_bytes` slims it without a change in what it draws (`tools/ntmod/slim.py`: like meshes and pictures once, unused ones gone, triangle lists as strips; numbers of meshes and pictures change, so look them up again after it). The effect pool holds about 12 MB; once a pack over 2 MB was asked for, one that finds no room gets a new part of 8 MB or more in GE window B (`fx_pool_grow`, hooks_models.cpp; log `[FXPOOL] effect pool: ... more at`). A pack without room is not loaded: `[FXPOOL] effect pool alloc(...) FAILED`.
- Pictures are stored in blocks 16 wide: a narrower one comes out scrambled (`Maker.picture` widens it).
- The runtime turns a trail's curve into triangles in a buffer it reserves at the first trail (`spline_scratch` in `runtime/src/psp_ge.cpp`). `[GE] spline patches: ... NOT allocated` in the log means that no fighter's trail is drawn; `PSPRECOMP_GE_SPLINE_LOG=<n>` lists the first n.
- **What a projectile looks like**: `effect` of its `magi` record is a bit number, 0 to 63, not an effect id. The game takes the FEPA records with that bit in the two words at +0x3C and +0x48 = 1 (first picture, follows the projectile), 2 (second picture) or 3 (impact); of several it picks one at random. A number of 64 or more reads past the words and shows a random effect or none. `Maker.shot` hands out bits from 32 up; 012's own fighters use the ones below. Its +z is the way it flies with `FX_FOLLOW_DIR`.
- **An effect at a place, turn and size of our choice**: `FUN_088A9DE8(bank = *(*(actor+0x390)+0x5C), id, 0, 0, 0)` starts the record whose +0x24 is `id`, tied to nobody (its model name must be empty: `Maker.loose`), and returns its handle. Before the next update write metres at +0, radians at +0xC (Rx·Ry·Rz), scale at +0x18 and set 4 | 8 | 0x10 in the flags at +0xDC. Example: `way_light` in `runtime/nt_engine.cpp`.

## Stage effects
Each stage's map package has a `<map>-effe.mpk` with its own hit effects, named `G00xx_<MAP>_<what>`: `UPHEAVAL_{FLOOR,WALL,CEILING,GRASS,WOOD,STONE,STEEL,CRY,DARKNESS,...}` (the floor or wall that breaks in a slam), `_LANDING`, `_GRIND`, and on Order's Sanctuary `ORG50_WATER_SPRAY` and `FOOT_WATER`.

How a broken floor is drawn:
- Vertex type 0x99, its own view matrix, after the stage and before the shadows and fighters: crack sheets (texture `4eef76518318c9a4`, 46 vertices) twice, once black (ambient colour 0) as the shadow and once lit, and plates that differ by stage (54 to 466 vertices; textures: `k_mark_tex` in `runtime/stage_live.cpp`).
- Blend word 0x076 with the source alpha doubled; the crystal stages add (0xA6, fixed B white). Depth is written while a piece is opaque, not while it fades.
- Pieces pop in from the middle over about 10 pictures, stand (creeping a little), and are gone after about 40 (Pandaemonium) to 118 pictures. On some stages the plates drop away at the end.
- Order's Sanctuary has only spray and rocks; on the Edge of Madness no plates were seen.

Water in the stages (texture ids). Only Order's Sanctuary's can be reached: `30d3a0d03f83f104`, `33e024893ff515c1`, the whole floor at y 0. The rest is scenery:
- The Rift: sea `31c25dab157eea6d` and waterfall `b046ecd45540d09b`, far outside. Crystal Tower: waterfall `eeaef7e1d874ae04`.
- Planet's Core: the Lifestream, `61f75f1c39bb556f` (a shell, y -80 to 88) and `9c705770a6832f7a` (slanted, y -29 to -17).
- Ultimecia's Castle: swirls `948a43e5ae278117`, `96e66d6573a4910f`, y +-28. Sky Fortress: clouds `c7a43056a3cbf346`. World of Darkness: streaks `821347708923088e`.

## Format corrections
- A material with texture id 0 (always with material flag 0x20; 26 of the characters have some) is a flat colour, not a missing texture: Feral Chaos' black swords and ground, many flashes and rings.
- MDL group floats are scale ×3, offset ×3, texture scale ×2, texture offset ×2. Prim +12 is the material index (−1 = untextured). Vertex type 0x98 has colour but no UVs. Material +20 is the destination FIX colour.
- An ANM is clips (durations) → sequences (lists of parts) → parts (one quad each, with a texture, tint and blend word). Its texture list has an 8-byte stride. Header +0x40 is the quad size and offset; +0x10 bit 0x80 = loop.
- Channels 26/30/150 spawn child nodes at mesh vertices; they are not trails. The trail is 105/106.
- A child of a piece that is fixed to where it was born stays with that piece's fixed place too, at any depth. Gabranth's burst swords (effect 46) are such grandchildren: placed by the effect itself instead, they all stab the same spot.
- Event 0x042A record 9999 picks the first FEPA record with id 9999, +0x34 = 0, bit `arg2` set in +0x44 and a bone the model has; `arg3` scales it. A trail tied to a motion instead never shows: `Maker.swing` makes the record, the timeline starts it. Byte 81 of channel 105 picks alpha (0, seen on a bright floor too) or added light (1). Event 0x022E sets the blade's hit reach, not the visual trail.
