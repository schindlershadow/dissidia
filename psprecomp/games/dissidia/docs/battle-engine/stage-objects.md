# Stage objects: what stands where, what breaks, and the Omega stages

From the decompile (battle overlay at `0x089DD4C0`) and the disc's files. The spectator viewer reads the same files:
`spectator/web/src/iso/stagelayout.js` (formats), `stagetime.js` (state over time), `stageobjects.js` (models and break motions).
Numbers are little endian, positions are in game units, angles in radians.

## Files

| File | What it holds |
|---|---|
| `map/<stage>.gmo` (per stage) | The meshes. **One mesh is drawn by many bones**: a bone's draw-part chunk `0x804E` names it. A reader that keeps one bone per mesh loses most crystals, pillars and platforms. Bone chunk `0x8049` = Euler rotation |
| `map/<stage>.id` | `DES4`: named positions, boxes and the stage's **points** |
| `map/maparc_<stage>_1.mpk` | `<stage>_fobj.fobx` (what breaks and what depends on what), `<stage>.enc` ([intro-camera.md](intro-camera.md)), `<stage>.fin` ([finish.md](finish.md)) |
| `general_archive/main/main.bin` → `objentry.bin` | object id → model stem: rows of 0x44 from +8, u16 id at +0, stem at +0x34 |

### `.id`

Eight u32 counts at +0x20, data from +0x40, tables in this order:

| Table | Row | Content |
|---|---|---|
| c0 `POS_` | 60 | name[0x20], s16 usable +0x20, position +0x24, rotation +0x30 (yaw = +0x34) |
| c1 `BOX_` | 60 | boxes |
| c2 `OBB_` | 96 | oriented boxes |
| c3, c4 | 44, 12 | not needed so far |
| c5 points | 0x4C | name[0x22], s16 part index +0x22, u16 flags +0x24, position +0x28, rotation +0x34 (Euler, Z·Y·X), scale +0x40. Same as the `INS_` bones of the GMO |

### `.fobx`

Table offsets in the header:

| At | Row | Content |
|---|---|---|
| +0x4C | 0x68 | **types**: +0 `objentry` id (-1 none), +4 break mode (0 = cannot break), +0xC delay, +0x18 mode |
| +0x58, 64, 70, 7C | u32 | lists used by the rows below |
| +0x88 | 0x24 | **one row per point**: s16 point, s16 type, s16 alternative `POS_`, u16 flags +0xA (bit 0 uses the `f_` model, bit 1 starts removed, bit 3 comes back), f32 timer +0xC in 1/60 s, list ranges +0x14..+0x22 |
| +0x94 | | groups (ranges + list) |
| +0xA8 | 0x10 | either / or pairs |
| +0xB4 | 0x18 | conditions: target, "on" range (table +0xC0), "off" range (table +0xCC); rows of 8, kind 1 = group, 0 = point |

`f_` models: motions `_010A` / `_011A` / `_000A` = break, `_020A` = appear. They borrow the map GMO's textures.

### Which table a fight uses

A stage has up to two tables with the same points and conditions but other start flags (and some other types): a **normal fight loads `<stage>01_fobj.fobx`, an Omega fight `<stage>00_fobj.fobx`**.
Stages without a `01` file (1, 8, 10, 15, 18-21) use `00` for both, `two05` uses `two00`'s, and stage 5 (`fiv00`) starts from its `01` table in both.
The archive's other tables (`02`.., `ev`) are the story maps'.

The start state is the table's raw "starts removed" flag, less the points whose condition hangs on something that is not there. The rest of a condition only counts once something changes.
Read from the running game (one u32 per point, all 34 entries of the stage list): **normal fights match on every point of every stage**, except stage 17 below.
Omega fights match too, apart from what their gimmick does in the first second: stage 1 (`floor_01` goes, `danger_01` / `dangerbox_01` come), stage 5 (`offpartsD1_02`, `offpartsE2_03` come), stage 16 (`sky00_01` goes).

Stage 17's `A_sky_01`, `B_doom_01` and `C_add_01` are flagged gone in both kinds of fight, and the game draws them all the time. Why was not found; the viewer keeps them by name.

## How a stage is drawn

From the GE state of every draw on every stage (Dec 2026).

* Order = the GMO's bone order, depth test "greater or equal", so of two surfaces at one height the later one wins. A bone with `AFTERDRAW` is drawn in a later pass.
* The sky and the far ground **stand still in the world and share their depth with the stage** (they do not follow the camera). Edge of Madness' distant swords are sunk into that ground.
* Colour = texture x vertex colour x ambient x 2, no lights, multiplied in screen (gamma) space. Ambient is 0x80, so the factor is 1; some attacks lower it.
* Alpha test: > 4, or the mesh's `ALPHAREF`.

Material chunk `0x8081` {state, on}:

| State | Meaning | In the material's name |
|---|---|---|
| 1 | fog | `_F` |
| 3 | back faces culled; off = two-sided | `_D` |
| 5 | depth write; off comes with blend `0x8094` {0, 6, 1} = light added on top | `_A0` |

Everything else uses normal alpha blending with depth write on.

Named records (chunk `0xF1`):

| Record | On | Content |
|---|---|---|
| `FOG` | model | rgba bytes, near, far. The game puts exactly these into the fog registers |
| `CLEARCOLOR` | model | the colour behind everything |
| `UVSCROLL` | model | number, du, dv per 1/60 s |
| `UVSCROLL` | mesh | the number of the speed it uses. `FUN_089B538C` sets a speed, Omega gimmicks change them |
| `UVPATTERNR` | model | flip-book texture, only `two00` (the viewer does not play it) |
| `BLUR` | model | the full-screen glow: the picture is copied, blurred and added on top, fighters included (the viewer does not do it, so the real picture is brighter) |
| `DISABLE_SEMITRAN(S)` | bone | this part does not fade when it is between the camera and the fighters |
| `PRIORITY`, `KIND`, `SYSTEMn`, `GLOW` | | no reader found |

Our own native port does not draw fog, so its pictures show far scenery clearer than a PSP would.

## State at run time

Manager `0x08B632A0` (created flag `0x08B63290`): +0x34 valid, +0x38 number of points, +0x3C pointer to one u32 per point (0 = gone), +0x110 actor list.

| Function | Does |
|---|---|
| `FUN_08818BF4` → `08819624` | breaks a point |
| `FUN_08818F84` / `08819080` / `08818E48` | shows / removes / removes silently |
| `FUN_08818F00`, `088192C8` | brings a point back |
| `FUN_0881BC9C` / `0881BD58`, `0881BBF4` | point appears / is removed (stage gimmicks) |
| `FUN_0881A2FC` | sets a point and propagates: groups `0881A454`, pairs `0881A594`, conditions `0881AC8C` |
| `FUN_0881A3C8` / `0881A410` | sets without propagation / reads |

Because of the propagation a broken pillar takes the rails and ledges that hang on it along (Planet's Core).

**What the game does not see is not drawn:** `FUN_08894B64(planes, boxes, 1, count)` marks each piece (+68 of its 80-byte record) by the game's own camera. The debug
camera (F2) and VR look from elsewhere, so `runtime/camera.cpp` `vr_stage_cull` marks all of them seen there. Without it pieces were missing with their full
ray-traced shadow on the floor (the ray-traced scene keeps what is out of view on purpose).

**Missing pieces are not always a fade:** in Order's Sanctuary point 5 is the middle basin with the whole floor, so a basin with holes on a whole floor is its finer mesh (`docs/GRAPHICS.md`, copies of a stage).
The fade is worked out from the eye that is shown (`stage_fade_eye`), not from the game's own.

**What the game's camera is inside of fades out:** map object `*(0x089D6AC8)`, 16 entries of 10 bytes from +0x612 (+0 point, -1 free; +4 hit now; +5 may go to 0; +6 strength
byte; +8 countdown). `FUN_08892FD0` adds a part, `FUN_08893DAC` eases it, `FUN_0889245C(map, pass)` draws it at that strength (0 = not drawn; bones marked `DISABLE_SEMITRANS`
stay, which is why loose faces were left with a full ray-traced shadow). It is about the game's own camera, so in the debug camera `runtime/camera.cpp` `stage_fade` draws these
parts whole. VR is not covered. These parts are not breakable.

**What breaks leaves the ray-traced scene:** once a point that stood there is 0 (`dissidia_stage_broken`, hooks_main.cpp), what is in view and not drawn is dropped
(`psp_stage_keeps_geometry`); before 30 Dec that was so on World of Darkness only, and on every other stage a broken piece left its shadow.
Test: script command `breakstage` (breaks everything; Crystal World 145 objects). Order's Sanctuary has 7 points and nothing that breaks in a normal fight.

### Crystal World's 115 crystals (read from the running game, Dec 2026)

In the Omega table (`nin00`) all 115 carry "starts removed" and "comes back" (5 s); the normal one (`nin01`) has other flags:

* **Normal fight:** always the same 39 are there, `hardCrystal_C_01..34` and `softCrystal_B_02..06` (in the normal table: not removed, no timer). Broken ones **stay broken**
  (one stayed gone for 33 s until the fight ended; in recording 134 five broke, none twice).
* **Omega fight:** none at the start. `FUN_08B547A4` makes them grow around the fighters, `08B549DC` takes the farthest away once there are enough, and broken ones can come again.
* The floors `scbXXon` hang on their crystals. The `off` floors `scb04off`, `scb040506off` and `scb06off` are there from the load on in both, although their condition says otherwise:
  conditions are only looked at when a point changes. In an Omega fight they go when their crystals first grow.

## Omega stages

`FUN_08B53890` picks the gimmick from the map name's prefix. **The GMO holds every phase at once**; the point flags say which one is there.

| Function | Gimmick |
|---|---|
| `FUN_08B5C674`, `08B5CFA8`, `08B5CD64` | World of Darkness: points 0x58 normal, 0x59 near, 0x5A far. From normal it goes to near when the fighters are closer than cfg+0x2C, else to far; from either back to normal. The fighters are put at (0, 4, 0) and (-2, 4, 6) |
| `FUN_08B52604` | three groups in turn, every cfg+8 seconds, warning cfg+0x2C before (`08B51D20` adds, `08B51B24` removes) |
| `FUN_08B545E0`, `08B547A4`, `08B549DC` | Crystal World's 115 crystals |
| `FUN_08B57884`, `08B563D0` | quake, flash, parts replaced |
| `FUN_08B5EEA8`, `08B60384`, `08B52EE0`; `08B5FCE4`, `08B5F6A4` | other stages, not read in detail |

## In the spectator stream

The publisher sends the point flags as `STAGE_STATE` (0x20, `docs/SPECTATOR_PROTOCOL.md`). Older recordings lack it; there the viewer
works the state out from the breaks' sounds and objects, the timers and the fighters' positions, so a switch can be slightly off.
Normal or Omega fight is told by the start state (newer recordings), else by a part breaking that only one of them has, a World of Darkness switch or the floors the fighters stood on; unclear counts as normal. Which crystals have grown is unknown there, so all are drawn.
