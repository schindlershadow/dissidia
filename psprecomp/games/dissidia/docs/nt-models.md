# Dissidia NT models in 012: per-fighter notes

Builder: `tools/ntmod` (recipes in `ntmod/build.py` and `ntmod/cast.py`), installer `tools/nt_mod.py`. NT assets come from the
user's own NT install and are never committed.

## Memory: any mix of NT fighters fits

NT bodies average 8.4 MB (16.5 MB at most). Since 17 Dec every copy uses one fixed memory layout with a ~290 MB model pool,
enough for a 3v3 where every fighter and every assist is an NT model, also online against a copy without the mods. See
roster.md "Fixed layout and the extended memory".

## Frame rate with NT fighters (18 Dec)

Two NT fighters draw ~400-500k vertices a frame (retail: ~35k). The GPU skins them for the screen, but contact shadows, RT shadows and
RT reflections also need each skinned draw on the CPU: `rt_capture` (world triangles for the RT scene) and `fighter_capture` (clip
triangles for the fighter mask), both from one CPU skinning of the draw (`decode_pos_color`, capture LOD). Desktop (RX 7900 GRE, the
user's settings: render scale 5, RT 3, SSR / SSAO / contact 3), Emperor vs Golbez, render thread CPU per frame (`[PROF] prim`):

| Build | prim ms | frame ms |
|---|---|---|
| before | 19.4 | 23.6 (~42 fps) |
| capture LOD decodes in place (no copy of the whole decode every frame) | 14.0 | 15.1 |
| + captures of skinned draws on worker threads | 7.4-7.8 (`list`) | 10.2-12.3 (~90 fps; now GPU-bound, GPU 9-11 ms) |
| retail models, same build | 3.2 (`list`) | 3.8 |

RP6 (its own settings: RT reflections Low, contact shadows off, 120 fps cap): 25.7 ms a frame inline, 22.4 ms with the workers (retail
models 8.8). Its render thread is still ~20 ms: the fighters' jobs come at the end of the scene, so the render thread runs part of them
at the join, the jobs' triangles are copied into the scene lists (~5 MB a frame), and the main draw path decodes / uploads 400k
vertices. Its GPU spends ~10 ms a frame refitting the RT tree of the fighters (174k triangles); refitting it every other frame took
that to ~6.6 ms but did not change the frame time (the render thread is the limit). simpleperf works on the test APK:
`adb shell run-as org.psprecomp.game simpleperf record -p <pid> -e cpu-clock --call-graph dwarf --duration 4 -o /data/data/org.psprecomp.game/perf.data`,
report on the host with the NDK simpleperf and `--symfs` pointing at the unstripped `game_and/libmain.so`. `PSPRECOMP_PROF=1` costs
~13 % of the RP6 render thread itself (clock_gettime per draw): compare frame times without it.

Worker captures: a skinned draw becomes a job (its GE state) that a pool (cores - 2, at most 6) starts at once while the render
thread goes on with the list; at the scene end, before the lists are cleared and before the capture LOD cache is cleaned at a frame
change, the render thread runs what is left and the jobs' triangles are appended to the scene lists in draw order (the same every
frame, so the RT tree is still refitted rather than rebuilt). Draws whose triangles are needed at once stay inline (stage glow lights, the glow pick, `RTDUMP`).
Switches: `PSPRECOMP_CAPTURE_MT_OLD=1` inline as before; `PSPRECOMP_CAPTURE_THREADS=N` (0 = inline); test aids
`PSPRECOMP_CAPTURE_MT_VERIFY=1` (each job also captured inline at the draw and compared, `[CAPMT] verify: ... 0 differ`; 15k scenes
equal) and `PSPRECOMP_CAPTURE_UNIQ_VERIFY=1` (the once-per-vertex transform vs the per-index one, `[CAPUNIQ]`).
Lag test switches (off: they put the fighters' RT reflections / shadows a frame behind):
- `PSPRECOMP_CAPTURE_LAG=1`: a scene gets the fighter triangles of the scene before (their jobs had a whole frame), so the render
  thread never waits for them. The game draws frames into two targets in turn, so the triangles go to the target of the scene being
  finished, not the one they were drawn for. RP6 render thread 18.5 -> 14.9 ms, frame 21.0 -> 19.3 (the RP6 is GPU-bound then).
RP6 again (24 Dec, NT Terra vs NT Kain standing still, 82k RT triangles, the user's settings with a 120 fps cap): 84 -> 96 fps.

| change | effect |
|---|---|
| the RT scene is built every second frame on Android, the frame between reads the last one (`rt_set_scene`; `PSPRECOMP_RT_DYN_EVERY=1` = every frame) | GPU 11.1 -> 9.2 ms. Turnip takes as long for a refit as for a full build (4.0 ms) |
| a draw blended for an in-between frame keeps the draw key of the one before when both have the same state (`ip_blended_gen`; `PSPRECOMP_KEYCACHE_VERIFY=1` checks) | render thread cycles a frame -16 %; 92 % of the keys used again |
| `.face` rows looked up by vertex type and count (`psp_draw_variant.cpp`) | -6 % (it went through every model's rows for each fighter draw) |
| while frames are late the render thread stays awake between lists and runs on the fastest core (`psp_frame_hint.h` `PspFrameBehind`; `PSPRECOMP_ADPF=0` = off) | lists 8.8 -> 6.5 ms |

Without the last one the others do not show: the clock follows how busy the thread is, so less work only meant a lower clock. Compare
`simpleperf stat -t <render thread> -e cpu-cycles` per frame, not frame times alone. Android parks the fastest core while it is idle, and
the kernel then gives a thread that chose it all cores back, so the choice is checked twice a second.

Desktop GPU (render scale 5, Emperor vs Golbez, the user's settings): the cost is the RT rays, traced in the half-resolution effects
pass (`psp_screenfx.cpp` pass 1, the 1210x680 two-output pass that shows as fbo20/fbo21 in `[VKPASS]`; it also does AO and contact
shadow). The scene itself is drawn at full resolution and takes ~0.2 ms, and FSR 1 only upscales the result to the window.
Check `rt_shadow_level` / `rt_refl_level` to turn RT off; `rt_shadows=0` alone leaves it on (the `[PERF] config` line shows VK_RT=).

| settings | GPU ms | frame ms |
|---|---|---|
| user's (RT shadows 3 + RT reflections) | 7.5-12.4 | 8-12 |
| RT shadows off | 6.1-7.2 | 7.3-8.6 |
| both RT off | 3.6 | ~4.9 |
| all effects off | ~2.0 | 2.8 |

So RT shadows (level 3 = 6 soft rays a pixel) are ~6-8 ms and RT reflections ~3-4 ms; the RT tree builds are ~0.7 ms.
Debug-only switches tried, no gain: `PSPRECOMP_RT_DYN_TRACE=1` (fighters' tree built PREFER_FAST_TRACE; paired runs GPU median
11.8 / 12.6 vs 10.5 / 11.1 ms) and `PSPRECOMP_RT_REBUILD_EVERY=N` (full rebuild period, default 30). GPU skinning for the RT / mask
captures was not done: both machines are GPU-bound, so it would not raise the frame rate.

### Six NT fighters (24 Dec)

Heaviest 3v3 (Gabranth, Emperor, Kuja, Ultimecia, Jecht, Kefka + two assists), Vulkan, render scale 2, RT shadows / reflections 3: 48 ms a
frame. The decode cache (`psp_ge_vertex.cpp`, 64 MB, emptied when full) was smaller than what six NT fighters draw in one frame (up to
~250 MB decoded), so every model was decoded and uploaded again on every frame: 0 hits (`[DECODE_CACHE]` lines). It now drops only entries
not drawn for 30 frames and keeps what is in use (limit 512 MB). Then a third of the render thread was hashing the vertices of every draw to
see whether they changed: a source that was the same for 30 draws is now checked one eighth at a time (`PSPRECOMP_DECODE_STEADY=0` = in full;
`PSPRECOMP_DECODE_STEADY_VERIFY=1` counts outdated draws: 2 of 800,000).

| ms a frame | before | cache | + steady check |
|---|---|---|---|
| heaviest 3v3 | 47-48 | 9.7 | 8.0 |
| typical 3v3 (Kain, Terra, Exdeath, Squall, Bartz, Tifa) | 27 | | 7-9 |
| same 3v3, retail models | 4 | | |

Captures for the RT scene and the fighter mask (same day): the game expands every model into draws without indices, so a worker skinned each
vertex ~4 times. `ge_decode_vertices_unique` skins each different vertex once (map per source, compared with the bytes on every use;
`PSPRECOMP_CAPTURE_GATHER_VERIFY=1`: 436k captures equal) and gives a triangle list without strip joins and back faces (rays hit both sides, the
mask is drawn without culling). 
A capture's result stays indexed (`CapTris`) and goes to the graphics buffers as parts (`PspTriPart`): each vertex once, and the triangle lists only
when a draw came or went. Which vertex carries which material byte in the mask is worked out once per model (`cap_split`; checked with
`PSPRECOMP_CAPTURE_MT_VERIFY=1`, `[CAPSPLIT]` / `[CAPMT]` lines). Copies are shared by a few threads (`psp_par_copy`, `PSPRECOMP_COPY_THREADS=0` = one).

The scenes have a triangle limit; draws over it get no RT shadow / reflection and no fighter mask (`[CAPLIMIT]` lines). It was 400,000 (RT) and
200,000 (mask), which left out draws even in a 1v1. Graphics cards now take 3 million (`cap_max_tris`); integrated graphics (Deck) and Android keep the small
limits (below). `PSPRECOMP_RT_MAX_TRIS` / `PSPRECOMP_RML_MAX_TRIS` override. RX 7900 GRE, user settings, 180 fps cap, ms a frame:

| | before, small limits | before, all drawn | now, all drawn |
|---|---|---|---|
| heaviest 3v3 with assists (up to 1.5 million triangles) | 8.4-11 (150 RT / 209 mask draws left out) | 21-29 | 8.8-10.5 |
| typical 3v3 (0.9 million) | 7-9 | | 6.4-7.1 |
| Gabranth vs Kuja 1v1 | | | 5.7 (3.5 with the small limits) |
| heaviest 3v3, OpenGL (no ray tracing) | | | 8.7-10.2 |

All drawn takes ~0.9 GB more graphics memory in the heaviest 3v3.

The same fights on the small devices (24 Dec, the player's own settings, ms a frame; Deck: Vulkan, RT level 3, render scale 3 of 1280x720; RP6: RT level 1):

| | original models | NT, small limits | NT, all drawn |
|---|---|---|---|
| Deck, heaviest 3v3 | 9-11 | 13-23 | 25-62 |
| Deck, typical 3v3 | | 13-36 | 26-38 |
| Deck, Gabranth vs Kuja 1v1 | 9-10 | 16-20, 48-52 with Kuja close up; RT level 1: 12-13 | 18-55 |
| Deck, heaviest 3v3, OpenGL | 27-34 | 16-29 | 24-37 |
| RP6, heaviest 3v3 | 16-17 | 19-22 (RT off 17.5-19, OpenGL 16-17) | runs out of memory |
| RP6, typical 3v3 | | 19-23 | |
| RP6, Gabranth vs Kuja 1v1 | 11.6 | 18-19 | |

On the Deck, ray-traced shadows on High are what costs near a fighter: Low (its default) is the setting to use with NT models. (Before Original Model Shadows, below: High now runs too.)

Ray-traced shadows and reflections see a near fighter as its stand-in, the original model of ~2k triangles in the NT model's pose
(`lod_rays_on` in `psp_ge_draw.cpp`, `psp_model_lod_draw`'s `rays`); the picture itself always shows the full model. Settings > Mods > "HD Models: Original
Model Shadows" (`model_lod_rays`, default on everywhere) switches it, for both: they share one ray-traced scene, so shadows alone would keep nearly all of the
cost. It needs the `.lod` files, which now also exist for the assists (`_a`) and the EX Mode / second form bodies (`.ex1.lod`, `.ex2.lod`: body sections of the
same GMO). `PSPRECOMP_MODEL_LOD_RAYS=0|1` forces it. Desktop's built-in GPU (Raphael, 2 CU), 3v3: 35-41 -> 19-20 ms
a frame, 406,285 -> 10,754 triangles in the ray-traced scene. Checked in close-up films of ten fighters (stand, run, attack, EX) against the
full models' shadows, and by drawing the stand-ins themselves (`PSPRECOMP_MODEL_LOD_SIZE=99`) for the 19 fighters with an EX body and Bartz.

What single options cost (25 Dec, start of a 3v3 of NT fighters, everybody idle, ms a frame; two runs each on the RP6 and Raphael, one on the Deck; Deck and
Raphael: ray tracing High; RP6: the player's own settings, ray tracing Low; the Deck runs have rollback-solid's joined strips, the others not):

| | Deck | RP6 | Raphael (2 CU) |
|---|---|---|---|
| "Simple When Far" on (default) / off | 10.4 / 10.7 | 12.5 / 13.4 | 19.7 / 21.6 |
| the same, every fighter far (`PSPRECOMP_MODEL_LOD_SIZE=99`) | | 8.8 | 17.9 |
| "Original Model Shadows" on (default) / off | 10.4 / 13.6 | | 19.7 / 35-41 |
| "Metal Reflections" on / off (RP6, Raphael: five metal fighters) | 10.4 / 10.3 | 12.8 / 12.6 | 20.6 / 19.2 |
| the same, Ray-Traced Reflections High | | 14.5 / 14.1 | |
| both ray-traced settings Low / off | 8.8 / 7.9 | | |
| Ray-Traced Shadows Low, Reflections High | 9.5 | | |
| the original models | 9.4 | | |

Joined strips (one run): RP6 12.6 -> 10.7, Raphael 20.5 -> 19.6.

The extras in a real 3v3 on the Deck (31 Dec, everybody fighting, Golbez attacking without a break, Vulkan, 3x, no fps limit, hidden run; ms a frame from
the start to the first knockout, 2-3 fights each of 15-35 s):

| | ms a frame | fps |
|---|---|---|
| all NT mods | 10.9 / 11.3 / 11.5 | 87-92 |
| without mods | 9.8 / 9.4 / 9.6 | 102-107 |
| mods, capes as cloth off | 11.0 / 10.9 | 91-92 |
| mods, NT effects off | 10.9 / 11.1 | 90-92 |
| mods, summons off | 11.1 / 11.6 | 86-90 |

So all of it costs about 1.6 ms, and no single extra over 0.3 ms: they stay on there. Stances were timed only with everybody standing (no clear
difference). Time real fights with `BT_NO_FREEZE=1` and `PSPRECOMP_TEST_NO_AI=0`: battle_test.py freezes the computer's fighters by default.

Ray-traced shadows on the fighters themselves (Character Shadows: Soft) were the GPU limit after that: the ray stopped at every triangle of
the HD body on its way (`k_rt_code`), 12-14 ms a frame for Kuja close up, 7-11 for Bartz (7900 XT, level 3). It now ends once less than 2 % of the
light is left: 4-5 ms for both, same picture. The per-triangle colours those rays read are in the card's memory where the CPU can write it
(`RtAccel::make_buffer` on_card), ~0.7 ms. `PSPRECOMP_VK_PASSPROF=1` shows it as the `mrt` pass. A tighter ray structure (`PSPRECOMP_RT_DYN_TRACE`,
`PSPRECOMP_RT_NO_REFIT`) made no difference. The ray starts 0.12 off the body, past the layers right at the
skin, which never counted: 6.2 -> 4.4 ms in the heaviest 3v3.

Mod version 12: triangles that were stored and drawn twice are left out (`mesh.drop_repeats`, last step of `fit_body`: opaque, same corners, UVs,
weights and slot). Where they came from: NT's own body has them twice (Garland, 22 % of all triangles), or two outfit sets of a recipe's
`extra` share them (Emperor, Gabranth, Kuja, Vaan). The back-face step also no longer copies lash cards that have their own backs (`has_back`).

Model files that do not fit in video memory log `[MODELS] heap 0x04110000 alloc(...) FAILED`: the game asks that 2 MB heap first and then takes
the model pool, so the line is normal for an NT model.

## Mouth shapes (18 Dec)

012 changes a fighter's mouth with its TexAnm LIP group (cells of a mouth picture); an NT face is a mesh with its own jaw,
lip and cheek bones, which the 012 skeleton lacks. NT's expressions are in `character/p_<code>/p_<code>_face.gapk` (G2A,
`ntmod/g2a.py`): default, attack, damage, guard, dead, summon. `ntmod/mouth.py` bakes the mouth region of the face once
per shape: default (bind pose), half (`dead`), open (`attack`), angry (`guard`), pain (`damage`). Only the mouth's bones
are posed: the jaw (the bone `attack` turns most: `bone_104` in every NT fighter), its subtree, and the face bones up to
2 cm above the lower lip, so the eyes and brows stay as built. Triangles that a shape moves leave the face and come back
once per shape; the region's edge does not move, so each copy meets the face exactly.

- Build: `build._eyelid_material` numbers the material slots (= the draw order): 1 the body, 2 one lid triangle (the draw the
  markers are read at), then the mouth copies (`...-mouth<k>`), the brow copies (`-brow<k>`), the lids and lashes (`-softlid`),
  see-through cards of a copy (`-softmouth<k>`), hair and card backs (`-soft`).
  `face.rewrite_rig` points the LIP group's cells at marker cells in the second sheet (`_01b`, also made for fighters
  with one eye group): one solid colour per shape, copied by the game into the eyelid texture's spare corner
  (480, 224). The retail LIP cells get shapes by pattern name (DEFAULT, HALF, OPEN / SHOUT / WIN, ANGRY, PAIN; SMILE =
  default), others by the nearest named picture.
- `build.write_faces` writes `<model>.face` (format in `mouth.write_face`) next to each model: the eyelid draw, the
  marker colours as palette indices, the copy draws. A DLC look's `.face` stays in `obj/` under the look's name.
- Runtime (`runtime/src/psp_draw_variant.cpp`, every `.face` in a mod's `obj/` folder): at the eyelid draw it reads the
  marker texel, then draws only the copy of that shape. `PSPRECOMP_DRAW_VARIANT=0` draws all copies (off),
  `PSPRECOMP_DRAW_VARIANT_SHAPE=k` always copy k (pictures: `tools/part_shots.py --env ...`),
  `PSPRECOMP_DRAW_VARIANT_LOG=1` logs each shape change.
- Brows (28 Dec, version 20): the same way, three copies of the brow region (`mouth.BROWS`: default, angry = NT `guard`, pain = NT
  `damage`; bones 187-190 and 195-201 in every NT face pack), picked by the EYE group's pattern (ANGRY, PAIN) through a
  see-through marker texel at `face.BROW_SPOT` of the first eye's cell. NT has no smile: SMILE keeps the default brows. They switch at
  once, as the lids do. `PSPRECOMP_DRAW_VARIANT_BROW=k` always copy k. None for Cecil, Garland, Exdeath and Golbez (no brow bones).
- Soft edges (28 Dec, version 20): hair cards and lashes have half clear texels. Drawn once, they blended with the sky and wrote depth,
  so hair and skin drawn later behind them stayed hidden: sky-coloured lashes, holes in the hair. The runtime draws rows with the
  soft flag twice (`ge_draw_prim_one`, `g_soft_pass`): alpha >= 128 solid with depth, then the rest blended without depth.
  A fighter that is fading (material alpha below 255) blends in both. `PSPRECOMP_SOFT_EDGES=0` turns it off. It needs game build and model
  of 28 Dec or later: `.face` holds the old rows for older builds and, after `BROW`, the rows with brows and soft edges.
- No mouth shapes: Cecil and Garland (no face pack), Exdeath and Golbez (helmets: no face bones), or recipe
  `'mouth': False` / `NTMOD_NO_MOUTH=1`. The lidless body (one body material) keeps the default copy only.
- The inside of the mouth (teeth, tongue: a closed part the recipes' `'drop'` lists, from before the mouth opened) comes
  back with the shapes on (`build._mouth_inside`): a dropped body part with a tenth or more of its vertices mostly on the
  bones the shapes move. The eye shells (on the eye bones) stay out. Its jaw half joins the copies, the upper teeth stay.
- Lashes (18 Dec): a recipe with no `'lashes'` gets its upper lash cards found (`build._find_lashes`): see-through,
  non-skin parts around the eye caps, less tall than the eye (taller ones are more shells over the eyeball). They then go
  onto the face-animation texture with the lids (`prep.lashes`), so a closed eye hides them (a second copy lies on the
  shut lid since version 10); before, every fighter but
  Lightning and the Onion Knight kept open lashes over closed lids. The interior pass keeps a part only below the eye
  caps and when it is not a copy of a kept part.
- Lower lashes inside a hair mesh (the Warrior of Light's part 9, Cloud of Darkness, Kefka, Kuja): whole pieces of a
  bigger see-through mesh that lie inside the eye caps' box (all corners, every triangle of the piece) and use a small
  patch of its texture are split off as a lash part 9x. A strand of hair that crosses the eyes reaches out of the box
  and stays (Shantotto's, Yuna's). Lash cards on two pictures each give a band of the strip (`prep.lashes`).
- Lid colour (18 Dec, MOD_VERSION 7): the lids were much darker than the face. They are painted from the eye opening of
  the face texture, which `prep.skin_gain` (x1.35) skipped (a hole in the face mesh: now filled), and they kept 40% of
  NT's dark socket painting plus a wide shade band. `lift` is 0.9 now and the shade band near the lash line is narrower.
- `.face` covers every body section (`charmod_gmo.swap_section`: the EX Mode bodies, Cecil's second form). A section
  whose face animation `rewrite_rig` left alone (no face sheet: Squall's 2p, Jecht's 2p) has no
  marker to read: its copy 0 stands in for the eyelid draw and reads shape 0, so it keeps the default mouth all along. A
  section with copy 0 alone (Sephiroth's lidless 2p) gets no rows. Without these, the game drew all 5 shapes at once.
- Move Studio: draws the copy the move's face events pick (`facetex.js` `ftMouth`, from the LIP marker cell), as in
  game. View options > **Mouth** shows one shape all along instead.
- Cost: the Emperor's face: 2932 triangles x 5 (one drawn).

## NT's intro, victory and defeat scenes (28 Dec)

Settings > Mods > "NT Intro and Victory Scenes" (`nt_scenes`, on by default, needs a restart). Converter: `tools/ntmod/scenes.py`; runtime: `runtime/nt_scenes.cpp` (files),
`runtime/hooks_io.cpp` (what is served), `runtime/camera.cpp` "NT's intro". Test: `tests/run_nt_scenes_test.sh`.

| File next to the model | What |
|---|---|
| `p_<code>_<n>p.gmo` | NT's motions after 012's own, named `NT_<012 motion>`; the runtime swaps each pair while the game reads the file |
| `p_<code>.scenes` | 012's camera rig with NT's victory and defeat shots (2220, 2230), swapped in the same way |
| `p_<code>.shots` | the intro's camera (1100, 1110): eye, look-at, up vector, field of view, 30 a second |
| `p_<code>.sounds` | NT's voices, effects and subtitles for the four scenes (`sound.table`), 1 to 4 MB each |
| `p_<code>.share` | what the other players of an online match get (`scenes.share`, multiplayer.md "NT scenes") |

- **The intro must not change the fight.** The first version put NT's shots in the camera rig and lengthened the stage's intro script. Both broke Battle Replays: a replay's pads
  count from the start of the battle, and the fighters are steered relative to the game's camera, whose state after the intro was another one. An online match with the scenes
  on in only one copy would have split the same way. Now 012's script, times and camera run untouched.
- **NT's camera is only drawn** (`nt_frame`, in the SetEye hook): from the shown fighter's motion time, with NT's lean (`nt_lookat` changes the up vector for one BuildLookAt; not in
  a headset). The shown fighter is the one whose own camera controller has the picture's eye.
- **The rest of NT's longer scene is a hold** (`nt_hold_step`): 012 leaves pose 1100 after 158 ticks, NT's lasts 368. At tick 140 everything but the shown fighter stands still, as for
  the tag partners' banters, until the scene has as much left as 012's pose. Online every player must have the scene (multiplayer.md "NT scenes"), else 012's
  plays on every copy. `PSPRECOMP_NT_INTRO_LENGTH=0`: offline too.
- **Tag partners' banters** are NT's quick pose (script 1110, `entrance_pose` in `tagteam.cpp`), and so is the pose of a tag-in: NT's whole intro is too long for either.
  `nt_actor(side)` (`camera.cpp`) gives sides 0 and 1 the two slot fighters and side 2 the partner whose banter is on (in the finish: a partner in the
  results pose), and camera, voice, words, mouth, parts, capes, feathers and near plane all go by side. The banter lasts 2.5 s, offline longer when his 1110 line is (`dissidia_nt_banter_ticks`);
  online always 2.5 s. `PSPRECOMP_TAGTEAM_NTLONGBANTER_OLD=1`: the whole intro, 6.1 s. Check: `sp_nt_banter`. A partner without NT scenes has 012's banter (2.5 s or his line's length), also between two that have them.
  NT's scene has room for one, and the partners stand 1-2 m apart: the other fighters are not drawn meanwhile (`g_nt_alone`, answered in `drawable_hook`; nothing in the game's memory changes). His first
  3 ticks keep the shot before (`kNtBanterLead`): he is still being placed.
- **Whose scene it is in a tag battle.** The battle setup names only the first fighter of each side. `dissidia_side_models(side, true)` gives the model of the fighter who stands there now
  (`dissidia_tagteam_side_model`: one made in the battle has a model of his own), for scenes, sounds, stances and cloth. A slot fighter off the stage (knocked out, parked at 5000, still in script 1210)
  is no fighter for any of it, and in the finish only the one in the results pose has NT's voice and sounds (`dissidia_tagteam_finish_shows`). Check: the `[FINPOSE] models:` line, `sp_ffa_finwinner`.
- **The step a motion makes the game take** (`trans_include`) is copied from 012's motion key by key, and that motion keeps 012's last frame: the game leaves out the step to a motion's
  end, so one frame more moved Ultimecia 2 mm. Of 22 fighters only her 1110 has such a step.
- The player's line, which 012 loads but plays only in the quick intro, is started with his name plate in the long one (`nt_names`, offline).
- The quick intro and the "vs" picture are NT's character select clip `decide`.
- **NT's camera goes along with the body it films** (`Retarget.camera`). It is scaled by hip height, but 012's bodies have other proportions: over the same hips a face is
  9 to 44 cm lower than NT's, so every fighter hung at the bottom of the picture (Vaan's "vs" pose: face in the picture 37 % of the time). Eye and look-at now move by how far the
  points in the picture are from NT's (nearest to the middle counts most, the face ten times), smoothed within each shot. Mean miss of the face: 0.45 -> 0.05 half pictures.
- **Keys are 32-bit floats** (`scenes.fine`), 012's own are 16-bit: their rounding (1 mm, 0.06 degrees) shook Ultimecia's head by 0.5 mm a frame, up to 2.2, which NT's
  17 degree lens shows. Now 0.035 mm, measured in the running game (`[NTSCENES] mt .. head ..` lines). The camera rig takes the place of 012's, so its keys are as fine as fit there.
- **Feathers** (event 0x072C, only Ultimecia and Sephiroth in the intro): NT's event files list none. 012's are timed to 012's motion and stood still during the hold. `.shots`
  ends with a list `FEAT` (tick, bone), one for each metre a wing sweeps; `nt_feathers*` in camera.cpp plays it as a set of its own that takes the place of the game's
  in memory only for the length of a call, random numbers included. The game's own go on unseen: replays and online stay in step.
- **NT's motions also play on 012's own models** (all 27 have the same bones in the same order). `<mod>/scenes/obj/p_<code>_<n>p.gmo` is the disc's model with NT's motions after its own and the
  recipe's `item` (`scenes.original`, 2 MB each); the camera files stay in `install/obj/`. The runtime uses it in three cases: the mod has only the animations
  (mod.json `animations_only`, `nt_mod.py --animations`), the NT model's mod is switched off (`scene_roots_off`: the folder is
  scanned after every other mod, so another mod's model of the fighter wins and then has 012's scenes), and "HD Models: Player Only" for the other side's fighter (served from room left right
  behind the real package, `PackageMods::add_region`, and its address given out as the "retail entry"). A mod that was removed, or one built before version 23, has none: 012's scenes.
  Nothing of it is on in PPSSPP-compatible mode.
- **Near plane** (`nt_near_plane`): 012's camera cuts off everything nearer than 1 m (camera object +0xC4; +0xC0 = {fov, near, far, aspect}). NT films faces from 0.64 m, so Bartz's and Kuja's
  heads were open when they bowed. 0.25 m while an NT scene is shown (intro shots; scripts 1200 / 1210 from phase 4 on), then the game's own value again.
- **Parts shown** (`.shots` chunk `PART`: script, tick, bone, shown): NT parks weapons it doesn't use 10 m under the ground. Two recipe keys turn that into 012's parts: `joined`
  (Gabranth's joined swords, victory frames 0-38) and `left` (Shantotto's defeat: she is taken away, a small figure of her stays). The model reads the table of shown parts (model entry +0x10C, 3 bytes
  each: bone, shown, alpha; +0x8E of them) in `FUN_0886A180`; `nt_parts` changes it only for that call, so the game's own state stays.
- **Weapons shown** (`named`, `bare_frames`): NT's `rtm/<scene>/*.bin` and `.gepk` name the items of a scene (`w_xxx_NN`) and it shows no other. In a part of a scene that names none of the fighter's own, 012's weapons are hidden (`PART`) and put 10 m under the ground (012's table of shown parts doesn't have Jecht's sword).
  Bartz has none in any scene; Vaan none in the vs pose and defeat; Exdeath, Jecht, Zidane none in the intro's first part. Where NT has one, 012's others are hidden (Bartz's copied axe). `joined` and `left` go before that.
  While all are hidden, the timeline's `effect` events start nothing (`nt_effect`, camera.cpp; offline only, effects draw from a shared random sequence): Bartz's fire of a copied weapon.
  A timeline's `summon_object` event brings nothing out in any NT scene (`nt_summon`, offline only): only Yuna's 1200 has one, 012's aeon behind her.
- **`summon`** also carries props with several bones: Bartz's eight chocobo feathers in the intro's second part (`light`: drawn with 012's models too).
  `PSPRECOMP_NT_SCENES_LOG=1` prints which parts 012 itself shows.
  A weapon is placed by the part that sits on the hand alone (`Slots.rigid`): its tassel hangs as retail's does, and counting it turned Zidane's blades 20 degrees.
- **`scene_rides`** (recipe: 012 bone, (012 bone a, 012 bone b, NT bone)): goes half with a, half with b turned as the NT bone is. NT skins Cloud's pauldron half to the chest and half to the
  upper arm (`bone_329`, `bone_300`); all on 012's `l_clavicle` it covered his face, all on the chest it slid off the raised shoulder.
- **`scene_strand`** (recipe: 012's bones, NT's first bone): Zidane's tail. NT's has 13 bones, 012's 3, so in the scenes each gets three joints (`joints.py`, as the fingers) that lie on
  NT's curve. In a fight they rest on 012's bones, whose bends are spread `soft` metres to both sides (`_strand`). The tail has to lie with its middle on the bones: 5 cm under them every bend was a dent.
- **`camera_stays`** (recipe, script: first frame, end, field of view, place): in these frames the camera stands where it is in frame `place` and turns with the body (`Retarget.stay`). No fighter uses it now (Golbez's victory did until his dragon was added).
- **`item`** (recipe: NT package, script, frame it is gone from): something NT's scene has beside the fighter, Tidus's and Jecht's blitzball. `add_item` puts it in the model as a part of its own (`nt_item`) on a new bone with rest size 0, so only the scene's motion shows it; `item_track` reads its way from NT's scene (clips with the item's bones). 012 has the ball as an effect (`P_TEN100_BLITZBALL_BODY`): starting that would change the game's state.
- **Effects during the hold**: the game's effect tasks, with the one that starts waiting effects, run on for the shown fighter (`kEffectTasks`, framerate.cpp), else Kuja's glows stood still beside his moving orbs. Recipe `paint` colours
  weapon pictures (his orbs are ice blue, their colour in NT comes from the effect).
- **Joints NT doesn't drive** (version 25). 012's helper bones round elbows, shoulders and hips stand still unless a motion turns them, so bent arms pinched. `Retarget._helpers` fits, from
  012's own motions, how each one follows its limb (1 to 6 degrees off) and writes them into NT's. Version 30: the shoulder armour (`*_shoulder`) too, seen from the chest
  (4 to 19 degrees off); fixed to NT's collarbone Sephiroth's stood 45 to 68 degrees off.
  Armour on the collarbone (Exdeath) also keeps its place over the arm's joint (`_seat`), else it stood 5 to 10 cm off the arm.
- **Hands**: 012 has one bone for the four fingers and one for the thumb, so fingers always close as one piece. `_finger` turns them so that their mean curve lies on NT's. The mesh
  rests in 012's grip, so the rest curves are needed: `hands.REST`, from each built model's `grip_rig.json`; make it anew when the grip fit changes. The turn of a wrist is shared with the
  forearm, but a small ring or bolt at the cuff goes whole with one of them (`fit.hard_pieces`).
- **Held weapons** (`_grip`): placed by the palms, by the hand NT has on them; two-handed ones are laid through both palms. Before, they kept NT's place over 012's shorter arms, so Kain's
  spear missed his hand. Jecht has no sword in his victory and "vs" pose on purpose.
- **Cuts inside a clip** (`jumps`): some NT camera clips hold two shots. Unmarked, the picture between them was blended.
- **The trembling was the zoom.** The render thread is up to a frame behind, and the zoom of NT's changing lens was read when a list was drawn, not when it was made. Each list now carries
  its own (`GePendingList::fov_k`, `ge_fov_list_scale`). `PSPRECOMP_VP_LOG=1` prints every camera drawn.
  The zoom is worked out after the camera update (`g_nt_fov`), not in SetEye: 012's own script changes its field of view between the two (first 24 ticks and last one of the quick intro),
  which drew NT's up to 30 % too long and then let it snap back.
- **Cloth NT doesn't drive** (version 26) stands as in 012's idle in every scene, then the springs swing it. Taken from the first frame of 012's own victory or defeat it was splayed for another
  pose: Exdeath's back skirt stuck through his cape.
- **Capes in the scenes** (version 28, `drape.py`): cloth, worked out while the mod is converted. The springs' limits count from the chest, so in NT's bowed and kneeling poses 012's chains held a cape
  out like a board whatever their settings. Now each cape is a sheet over its chains (`mant` bones), fixed along its top, that falls on NT's own body and on the floor; the bones get its shape as keys and
  the runtime leaves its springs off them (`.shots` chunk `HELD`: count, bones; `nt_springs`). It is the same with 012's models and on both sides online, and costs the game nothing.
  - **Rest shape**: a built cape doesn't lie on 012's bones (NT models Bartz's blown back). `capes.py` has each one's measured middle lines; make it anew after a change to a body's fit:
    `python3 -m ntmod.drape <disc> <mod folder>...`. Without a row there the cape hangs along 012's bones.
    Where three chains meet none has much weight, so the Onion Knight's second was hung 20 cm below its top and swung through his back: such a cape is measured by its whole weight (`LOW`).
    One that is a piece of its own, held at its top, is measured with that top (`SHEET`: Terra's third, Gabranth's).
  - **Its top** goes with the nearest bone NT moves, or with the chest where it is below the hips' height and would hang from a collar bone: Golbez's raised arm swung it a metre out before him.
  - **The body it lies on** (`Retarget._body`) must not hold NT's own cape, what hangs from the chest below the hips, or hair (the Onion Knight's plumes held his up). Down on the knees skirts are left out too.
  - **After a cut** to another pose (`leaps`) the body comes from standing to it first and the cloth comes to rest on it; none of that is shown.
  - **Stiffness** (`SHEAR`, `BEND`): 0.3 / 0.12 let a cape stand up by itself like a shell. `WIDE` keeps a soft one from twisting into a rope.
  - A bone keeps its length where cloth folds up on the floor, so there it is laid flat.
  - `PSPRECOMP_NT_CAPES=0` gives the springs back. Skirts are still theirs, and can show through a cape.
- **Cuts between poses** (chunk `CUTS`): there the springs that still run get 60 rounds to settle before the picture is shown.
- In NT's scenes the cape's pull is straight down (`nt_springs`, camera.cpp): the saved direction only turns with the actor, and NT turns the body itself.
- Bartz's cape needs `loose_from: wep16, wep17` in his recipe: retail draws his only in EX, as weapon parts, so NT's had been stiff on his chest. `loose_from` is per NT package: his red
  outfit needs its own. `swing` (parts): NT's cape flares out past the reach of 012's chain, so its hem had stayed on the chest and stood out like a board when he bowed.
- **Finger joints** (`joints.py`, version 27): 012 has one bone for four fingers and one for the thumb. The models get three per finger under those: the scenes' motions
  move them, and `curl.py` in 012's own motions (recipe `hand_reach`: how far an empty hand may open, Garland 1.0). 012's own models get the bones without skin, so a motion's bytes are the same for both (online). Up to 113 bones (Bartz), the game's limit is 128.
  `hands.py` holds where each model's finger joints and tips lie at rest; after a change to the grip fit make it anew from fresh builds:
  `python3 -m ntmod.hands <mod folder>...` (reads `grip_rig.json`; Lightning has none, her rows stay). Straight tips in that table closed every hand about 40 degrees too far.
- **Summons** (`summon.py`): Yuna's Valefor and Golbez's Shadow Dragon are part of the model and shown in their scenes only, with the NT models only.
  `script` may be several scenes, `costumes` names another item for an outfit. The clips with the most bones are the creature's: Golbez's own 61 bone numbers are also numbers of his dragon.
- **Effects** (`effects.py`, recipe `effects`, version 29): Exdeath's rift with its sparks and flash, Cloud of Darkness's smoke and flash in the defeat. They are flat cards in the
  fighter's model on bones of size 0, shown by the scene's motion only. Place, turn and time come from NT's records in `Event_<scene>.bin` (`EV_<name>`; the rift is on bone 21), the
  pictures from the scene's `.gepk`. NT's particle programs are not read: growth, sparks and smoke are written by hand after the reference clips. The see-through rims need the `.face`
  row "soft", which 012's own models don't have. Since 30 Dec all ten fighters that have effects in NT's own scenes have them (`KINDS`, `SPRITES`; recipes at the end of cast.py): also
  Terra's hand (quick intro), Kuja's ten orbs, Firion's weapons, Garland's sparks, Jecht's shot, Shantotto's smoke, Golbez's flakes. A stream's card stays where its place was when it
  began, so a moving hand leaves a trail; `effect_sets`: how many of a kind there are at once. The bones are `nt_fx`, beside an item's or summon's `nt_item` (`Extras`); 128 bones at
  most, so Golbez's dragon has 30 (as near as with 36) and his flakes are 70 to a card. An item with a clip of its own (`hangs`: None) is not always there: NT puts it 4 m under the floor meanwhile. `parked` reads those frames from its clip and the part is hidden in them (else Noctis' sword stood in the air before it came). `scene_events` pins a scene's NT event where the best-view pick is wrong (Exdeath: 30100, which goes on with the rift; Terra and Garland, see "Which NT scene is which").
  A record names what its bone belongs to (the fourth number at +0x50: 0 = the fighter, 3 = the item of the scene): Golbez's flakes are on his dragon, Jecht's glow is on the ball.
  A model stores all its parts in one range of UVs: a part added to a finished model goes through `body.add_part`, which widens the range and stores the others anew. (With `write_parts` alone Firion,
  Garland and three EX bodies lost their pictures.)
  A card has no brightness of its own: what fades is several cards on one place that go out one by one (`KINDS`, a tuple). The
  renderer blends every bone between two game frames, so a card that goes out would be there half as big for a picture: it goes 1 km under the floor first. A flash is as large as NT's, not as it looks good near by: look
  where the camera is.
  `effect_hands`: a card near a hand follows this body's own hand (Terra, Firion). `items_gone`: scenes in which 012's own orbs go under the floor because NT's are shown (Kuja).
- **Zidane's braid** (`scene_braid`) hangs down, lies on his back, or falls over the side of a head bowed level. It aims the hair, not the bone: NT's lies 34 degrees off the bone's x axis (`hair_way`). **Yuna's dress** (`scene_dress`: bone, axis out of the cloth, depth, lift) spreads on the floor when she kneels;
  `scene_hems` gives a costume two more bones for the hem on her shins, which a fight leaves at rest.
- **Forearms** (`_forearms`, version 26): NT spreads a hand's twist over three bones along the forearm, 012 has none, so the skin blended up to 150 degrees at the wrist and went flat.
  In the scenes the forearm takes half of it, 45 degrees at most; the hand's place and turn stay. 012's own motions (fights) keep the whole twist at the wrist.
- **A fighter NT takes away** goes under the ground there, the weapon's bone does not (Exdeath's defeat): it is put away with him. Shantotto's held staff is `wep1`; `wep0` is her EX scythe.
- **Sounds and words** (`ntmod/sound.py`, format in its head; runtime `nt_sounds_step` in camera.cpp, `psp_audio_play`): played on the drawn scene's clock, beside the game's own mix, so nothing
  in the game's memory changes. While they are on, 012's line starts silent (`nt_line`), its caption shows NT's words, and its pose sounds are left out (`dissidia_nt_quiet`). Both NT languages are
  in the file; System > Voice Language picks one, the words are always English. Steps of these scenes always sound like stone (a fight's footsteps: audio.md "Footsteps"). **Offline only**: online 012's line stays for everybody.
  - The quick intro's motion has no line in NT: it borrows the long intro's last one, from the pose's start (it lasts 2 s, NT's line comes up to 1.9 s into its own event). In the "vs" shot after a long intro it is left out, else he says it twice.
  - The enemy's pose already runs unseen during the player's shot and starts anew for his own: his sounds count from there.
  - **The words come with the voice** (`nt_words_wait`, `nt_words_step`): 012 shows a line's words as the scene begins and for 3 s, NT's voice comes up to 5 s later, so they were gone by
    then and the line seemed late. The caption (finish object + 14476, banter + 160: +24 shown, +28 ticks shown, +32 ticks to show) is hidden until the voice's tick and stays for the whole clip.
    While the long intro is held its task is held too: `dissidia_nt_held_step` steps the caption.
  - NT's sounds are mastered to full scale: played at 0.8, and the mix is rounded off above 22000 while one plays (`mix`), else the victory music clipped.
  - `PSPRECOMP_NT_SOUNDS=0` = off, `PSPRECOMP_NT_SCENES_LOG=1` prints each one, `PSPRECOMP_AUDIO_DUMP=<file>` records the mix (it appends: delete the file first). A test's voice language comes
    from its settings file (`BT_VOICE=jp`), not from `PSPRECOMP_VOICE`.
- Check after a change: a Battle Replay with an NT fighter must end with `[REPLAY] over at frame N of N` with the scenes on (`PSPRECOMP_REPLAY_PLAY`, [battle-replay.md](battle-replay.md)).
  `PSPRECOMP_NT_SCENES_LOG=1` prints the drawn camera, `PSPRECOMP_NT_SCENES=0/1` overrides the setting.

### Which NT scene is which (30 Dec)

`rtm/p_<code>_<event>/Event_*`: 10000 / 10100 the intro's first part (75 frames), 20000 / 20100 / 30000 / 30100 four versions of its closing part (110 frames), 40000 victory, 50000 defeat,
`charaselect_..._decide` the "vs" shot (012's quick intro). `p_six100_30000` is therefore Terra's intro with the raised hand, not a victory in Trance. `scenes.version` picks the version with
the best view; Terra's pick was the sword pose without effects, so she and Garland are pinned to the version that has them.

| Fighter | Effect records in these scenes | Shown |
|---|---|---|
| Terra | mist at her hand: vs, 20000, 30000 | vs, intro (30000, since 30 Dec) |
| Kuja | ten orbs; holy's shot and flash in the intro | all (flash since 30 Dec) |
| Garland | sparks along the sword: 20100, 30100, 40000 | intro (30100, since 30 Dec), victory |
| Firion | glints of 7 weapons and a flash: 20100, 30100; glints in 40000 | all in the intro we use (30100; flash since 30 Dec) |
| Jecht | 40000: glow, trail and wind of the shot, a flash at the kick | all (flash since 30 Dec: it had been far too small, the camera is 13 m away, NT's is 3 m in radius) |
| Golbez | flakes: intro, victory; a flash in 40000 | all (flash since 30 Dec, on a bone of his dragon's, which has 30: as near as with 31) |
| Exdeath | rift, sparks, flash | all |
| Cloud of Darkness | 10000 warp and particles; 50000 smoke, flash, a ring | all (ring, and the defeat's flash in its own colour, since 30 Dec; the ring's picture is number 7 of 50000's own package, BC3) |
| Shantotto | 50000 smoke | all |
| Bartz | feathers: 20100, 30100 | as his scene item |
| Kain | a ring for 10 frames: 10000 | no: we use 10100, the better view |
| the 16 others | none | - |

**A victory in EX Mode.** 012 has no second one: it plays script 1200 with the same pose, on the EX body if the fight ended in EX Mode (filmed with 012's own models: Terra, Onion Knight,
Garland, Cecil). An EX Burst ends EX Mode, so after one the normal body should appear (from [ex-assist.md](ex-assist.md), not filmed). NT has own scenes for three other bodies: Trance Terra (six101), Sage (thr102), both the normal scene's
shots and body motion (Trance without the sword), and Cecil's Paladin (for100_40000), a different one.
Cecil wins as the body he has when script 1200 starts (recipe `form_scenes`: {section: scripts}, any fighter with a body in `ex` can have it):
- Converter: that body's scene counts as script `1200 | 1 << 16` in `.shots` (camera, `PART`, `CUTS`) and `.sounds` (voice, effects, words, lips). Its motion is `NT_1_<012's name>`, last in the
  model. The `.shots` chunk `FORM` (count, then script and the motion's place from the last) names it. A program from before this reads the file and shows the Dark Knight's scene.
- Program (`nt_play`, camera.cpp): 012 starts every script in `FUN_0882F0D4`. If the fighter's body byte (actor +0xD60) has a scene in `FORM`, the two motion records change places in his model until his next
  script starts. The motion number stays 012's, so its timeline runs as before. The camera is only drawn (as the intro's): 012's rig has no room for more shots.
- The fight is over by then, and 012 already lets each machine show its own side's scene, so no fight, replay or online state depends on it.
- "NT Intro and Victory Scenes" off, or no NT mod for Cecil: 012's own victory, for both bodies. Animations only: NT's scenes on 012's models, with the same choice.
- Films: Saint's Fall is the attack that makes him the Paladin (`+0 action 1528 player` in a test script), then `ko cpu`.
- His defeat (for100_50000) is the same scene for both bodies in NT; the converter fits it to the Dark Knight, and the Paladin's mouth does not move in it (`.sounds` has lips for the Dark Knight's scenes only: none).
- Lips: his model has no eyelids of its own, so his `.face` had no draw that reads the mouth's shape and showed the shape of the fighter drawn before him. `write_face` now marks such a
  body as one without markers: shut in a fight, NT's shapes in the scenes. Kain's is the same; he gets it when he is built again.

**Garland's cape in EX Mode is white in 012 too**, with the same violet markings (012's own EX body filmed beside ours).

## Outfit sets: G1M 2 or 3, not both

Most NT packages hold two variants of the outer pieces (G1M 2 and G1M 3: helmet, torso, hips, arms with nearly the
same vertex counts). Loading both draws two outfits in one (Garland's body looked wrong; Warrior of Light's z-fought).
`recipe['g1m']['extra']` names the extra G1Ms; parts are numbered by their place in that list (first extra = 100s,
second = 200s), and `drop` applies to G1M 1's parts only (a `drop` of 2xx never did anything). To compare the sets:
`NTMOD_G1M_EXTRA=2` (or `3`, `2,3`) overrides the list for one build.

## Hair tint: the right texture

`recipe['hair']['texture']` is the picture the hair tint scales. The survey's draft picks the texture of the biggest
hair-card part, which is not always the hair: on Onion Knight it was texture 0, his helmet plume and fur (white in NT
and 012), and the tint turned them brown; his hair is texture 25. Check the hair-card parts' textures in the survey
table (several textures = the biggest may be a plume, fur or a cape).

## Hands and weapons (every recipe)

- **Hand turn** (`fit.hand_roll`): the body fit maps each NT hand by its knuckles (the finger chain roots) and its thumb
  root onto 012's `fing3b` / `fing1a`, not only by the forearm's direction. NT's rest hands are turned against 012's
  about the forearm, and the shortest-arc match kept that turn: Squall's fist closed over the top of his gunblade's
  handle instead of round it. The build logs `<side> hand turned N deg`.
- **Retail hand pose** (`_grip_to_retail`, every recipe with `grip`, both hands, 17 Dec): 012 has one bone for the
  four fingers (`fing3b`) and one for the thumb (`fing1a`), and its motions only turn those. So the NT finger joints are
  bent until, at rest, the NT fingers and thumb lie where retail's mesh is; every motion then closes both hands the
  same way, round the weapon or relaxed as retail's are. Fingers: one bend per joint (knuckle, middle, end) shared by
  the four; thumb: a free turn at its root plus a bend. Each is the pose with the least mean distance between the NT
  and the retail vertices on that bone, both ways (a search, 16 -> 1 deg steps), in GMO space after the body fit.
  Log: `grip LeftHand: retail pose copied: fingers [k, m, e] deg (before -> after), thumb turn [x, y, z] bend b (...)`.
  Kain: the held thumb went from 38 deg off retail (pointing back at the wrist) to 2. `grip['adjust'] = {hand:
  {'fingers': [k, m, e], 'thumb': [x, y, z, bend]}}` is added on top (degrees); `grip['fit'] = False` or
  `NTMOD_NO_GRIP_FIT=1` brings back the fixed bends below.
  The fitted joints (GMO space, after the adjust) go to `<mod>/grip_rig.json` (`{model file: {set: hd | hd_<costume>,
  hands: {palm, adjust, fingers: [[joints]], thumb: [joints]}}}`); the Studio's grip editor (`studio/grip.js`) bends the
  shown model about them with the same maths and saves `<mod>/grip.json` (`{set: {hand: adjust}}`), which `nt_mod.py
  install` reads before the build (`recipe['grip_adjust']`) and keeps.
- **fx_shaders**: `nt_mod.py install` merges the mod's lit draws into `<mods>/fx_shaders` and then deletes the mod's own
  `install/fx_shaders`: the runtime reads only the shared folder, and the copy counted as a second version of every
  shared file ("conflict" on every NT mod in Settings > Mods).
- **Finger curl, the older guess** (`_curl_fingers`, with `grip['fit'] = False`): `grip['fingers']` / `['thumb']`
  degrees, only on the hands that hold a weapon in the rig (a `wepN` part on an `r_wep*` / `l_wep*` bone,
  `_held_hands`; `grip['hands']` overrides). The palm side comes from the bones (thumb x fingers on a right hand, the
  reverse on a left), not from the hand mesh's thinnest direction, which a glove's cuff turns sideways.
- **Thumbs** (`_thumbs_to_retail`, the hands the pose copy left out): each NT thumb is turned about 012's `fing1a`
  joint to point where retail's thumb does. A turn over 75 deg is left out (no thumb-to-thumb match: Onion Knight's
  gauntlet).
- `'retail_hands': False` (Lightning's recipe: her hands were fixed by hand first) leaves out the hand turn, the thumb
  turn and the bone palm side, so her hands build as before.
- **Checks in the build log**: `hand check r_hand: NT vs retail fing3b N deg, fing1a N deg, past the wrist ...` (the
  finger / thumb vertex centroids from the hand bone, and forearm weight past the wrist). `NTMOD_HAND_DUMP=file.npz`
  saves both hands' vertices for a plot.
- **Weapon placement**, after `fit` / `best` and `match_length`, for weapons on a hand bone (`*wep*`; holsters, wings,
  capes and Garland's chain bones are left as fit put them):
  - `Slots.tilt_align`: turned about the grip up to 20 deg to the turn nearest the retail weapon (bent weapons such as
    the gunblade sat 10-13 deg high); kept only for a 10% better match, and not where the shapes differ (match > 0.15).
  - `Slots.grip_align`: moved across its length so its cross-section at the bone sits where retail's handle does
    (the NT axis runs through the bone, retail's handle lies in the palm 0.03-0.07 off it); not where either weapon is
    > 0.1 from the bone or the two sections are > 0.15 apart. A low-poly shaft has vertices only at its ends (Kain's
    lance: 0.75 from the bone to a vertex, 0.015 to its axis), so the distance and the section there are its axis line's.
  - Turn either off per recipe with `weapons['tilt_align'] = False` / `weapons['grip_align'] = False`.

## Loose bones: what the game swings (every recipe)

The fit gives an NT vertex only the core bones and fingers; NT's own cloth / hair / cape bones were folded into their
parents, so those pieces moved rigidly. Retail rigs swing or bend many more bones (capes `mant*`, `cloth*`, skirts,
hair, tails, ribbons, fur, wings, belts, shoulder pads, toes; survey: every fighter has some).

- Body (`_loose_weights`, after the fit): only vertices that NT weights to its own extra bones take part (faces and
  skin keep theirs). A connected piece of the mesh (a hair card, a coat flap) goes over whole or not at all: when a
  third of those vertices are within 3.5% of the rig's height of retail vertices on extra bones, each vertex takes the
  blend of its 4 nearest such retail vertices' weights, in proportion to its NT share on extra bones (top 4 bones
  kept). Retail's twist helpers (`*arm_help`) are left out: the fit's forearm share does that. NT's ToeBase share goes
  to `l_toe` / `r_toe`. Off per recipe with `'loose': False`. The log: `loose bones: N vertices in P of Q pieces onto
  B retail bones (...)`.
- Body, the rest (`_chain_weights`): hanging vertices of pieces that failed that vote (NT's cape / coat / sleeve is
  longer or wider than retail's: Firion's and Golbez's capes, Kefka's cape) go onto the nearest segment (bone head ->
  child head) of a retail extra bone retail skins vertices to, within 12% of the height, blended with the bone's parent
  near its head and its child near its tail, by their NT share on extra bones; not when a body bone's segment is
  nearer (Tifa's bangs stay on her head, not on her back hair's chain). Off per recipe with `'chain': False`
  (`NTMOD_NO_CHAIN=1` for a test). Log: `loose bones by chain: N more
  vertices (...)`. `NTMOD_LOOSE_DEBUG=1` logs the NT extra bones and the retail bones nothing landed on.
- Material maps (`prep.material_pic`): kind 2 is metal (blue) / smoothness (red: 0.9 on eye gloss, 0.2-0.6 on
  armour, 0.05 on capes; written turned round, as roughness), except on the skin shader
  (submesh name has `Sss`: faces, hands, eyeballs), where kind 2 is subsurface data. Read as metal / roughness it
  made the eyeballs mirrors of the sky (blank pale eyes on most fighters), so skin parts take only kinds 3 and 5.
  NT marks all of Kefka's cloth as metal, so its smoothness decides that it is cloth.
  A map with (almost) no smoothness (mean under 8 of 255) gets no metal either: Yuna's white dress is marked metal with smoothness 4, and matt metal is drawn dark grey.
  `no_occlusion` in a recipe: submeshes whose kind 5 map is not occlusion (her feathers: strand noise that made them dirty).
- Knees and elbows (v15): `motion.mend` leaves a limb's own bend alone. Taken for torn cloth, its weights were spread
  over about 25 cm on every fighter: soft knees, and Tidus's came out of his shorts.
- Weapons (v15): `'slide': (slot, ...)` moves a weapon along its own length to retail's (the fit centres a two-ended one
  on the hand); `'seat_handle': (slot, ...)` puts the handle end on end and in line with retail's, for two weapons the
  game joins (Gabranth's). A slot left empty on a shared picture is written first, so its blank stand-in cannot
  overwrite the picture (Bartz's swords were white).
- `_whole_capes` (v15, every fighter): a cape's hem next to the coat took the coat's bones (up to .97) and stayed behind when
  the cape flew. In a part that is mostly cape, such vertices take the weights of the nearest clean cape vertex.
- `motion.places` (v15, every fighter): `mend` and `settle` treat vertices at one place as a texture seam, but not where a
  left and a right limb only touch at rest: Zidane's boot tops averaged there, and a spike hung between them.
  One place = within 0.3 mm. A 0.01 mm grid parted vertices that lie together, they got different weights, and the
  Emperor's cape tore from his mantle when he was hit.
- `'skirt': [{'parts', 'bones': 'cuffs'}]` puts a dress on the bones of retail's dress (closest point on its surface).
  Ultimecia's rode on her thighs and shins, so a leg kicking back came through it and the train folded up.
  `'legs': 0.7` (her closed black gown, 3rd costume) gives the cloth that share of the legs' movement, left to right round the middle: a heel no
  longer shows through its back in attacks (part of the leg outside, mean of 320 poses: 5.5 % -> 3.3 %, torn edges 142 -> 27; 0.85 and more, or a wider
  gown on top, is worse). 012's strides are made for a dress open in front, so in a run a shin still pushes through: `'dye': True` gives the
  part of the legs hidden at rest the picture of the gown's outside over them, and it reads as cloth over a leg.
  The Emperor's pink hip cloth too (a thigh stood out of it at rest), `'out'` 2 cm further from him: his hip still showed in a run.
  `'tuck'` moves the body under it 2 cm in: the rest of his hip showed as a speck in a jump (102 of 426 checked poses, now 11, all but a few with
  his thigh lifted past the cloth, as retail's). Not the Onion Knight's: NT's cape hangs closer, it came through it.
  `'dye': 0.05` (a number = metres) paints what is left: the hips too, but only skin straight under the cloth within that distance (295 triangles).
  Filmed in idle, run and five moments of a jump from three sides: no hip shows. The purple flecks on the cloth are in its picture.
- `'straight': [{'part', 'x', 'z', 'y': (from, whole at)}]` hangs down a cape NT models with its points blown out and back
  (the Emperor's two other outfits); retail's motion spreads it, and spread twice the points curled up.
- `'unused': (bone, ..)`: bones of the 012 fighter that no vertex may use, because they swing with something the new one has not (Bartz's `pad`).
- `'apart': (part, ..)`: an NT part whose big separate pieces lie over each other (Noctis' coat and the shirt under it): each counts as a layer of its own, so the outer one stays outside.
- `'cords': {part: (from, on)}`: thin cords and pendants that would hang in the air are laid on the nearest place of the parts `on` and move with it (Noctis' second outfit: on the half cape).
- Golbez's shoulder pads are on the chest (`pin`). NT never moves them on it: 0 degrees and 0 cm in all its scenes, whatever the arms do. On 012's
  `*_shoulder` bones, which turn 40 to 120 degrees with the arms, they stood 10 to 30 cm too high in scenes and fights. Check armour against
  NT's own posed model before giving it to a bone 012 moves.
- Golbez's cape: `wrap` has `'neck': ((x from, to), (y from, to))`, its edge at the nape on the chest. On the shoulder
  pads it slid down his back when they tilted. `'line'`: [(x, z)] it hangs along, seen from above, in place of retail's. His hangs flat behind both arms, as NT's
  (version 30): laid round his shoulders to the front like 012's, his arms came through it. `'under'` (`_under_pads`): the part inside his
  shoulder pads stays on the chest as they do, comes out below their
  rims, and `edge` lays its front edge from the chest over the front of the upper arm, round it and down behind: NT models a flat strap there and
  its cloth sim drapes it. One smooth sheet joins the two (`_smooth_band`), pushed out of his body. The cloth on the
  arm (`arm`, `reach`) is on two bones of its own, `l_cloak_00` and `r_cloak_00` (recipe `cloak`, `joints.cloaks`; the fit puts it on 012's `*_shoulder`, the last build
  step moves it over). `scenes._cloak` moves them, in the scenes and as keys in 012's own motions (`curl.fight`): with the arm while it hangs, points out or back; an arm
  swung to the front leaves the cloth, which goes back to the chest, turn and place. On the arm's own bones it sat round a crossed arm like a sleeve, and on `*_shoulder`
  012's fight motions lifted it through the pads. Upper arm edges through the cloth, mean per pose: idle, victory, defeat 0, fights 2 (44 before any of this).
  012's own model gets the bones without skin (same motion bytes, online). With the dragon Golbez has all 128 bones the game has room for. Measure `capes.py` REST again after a change.
- Faces stretched in motion (Cloud of Darkness, the Emperor's default outfit): NT's face has bones of its own (eyes,
  mouth), so the loose-bone pass (`_loose_weights`) took the face for a hanging piece and put it on retail's hair bones.
  The face part, the lid caps and every skin-shader part (`Sss`) are now kept off it, and so are small pieces lying on
  the face (eyelash cards inside the hair mesh: CoD's swung out of her eyes). The build log says how many.
- Chains NT folds where retail spreads (`_repose`, recipe `'repose'`, Ultimecia's wings): NT keeps the wings folded
  down at rest and retail's wing bones swing them from that start, so in motion the lower wing stayed on the body and
  stretched into curtains ("only half moves"). Each spec turns the NT chain root -> `mid` onto retail's `g0 -> g1`
  and the rest onto the way retail's mesh on `g1` runs, and puts the vertices' NT chain weight onto `g0` (root half)
  and `g1` (the rest), over the loose-bone pass. Log: `repose bone_400 -> l_wing1b / l_wing1a: ...`.
- Eyes see-through with live lighting on: the eyelids (body material 0, clear where the eye is open) are drawn
  first, and the FX shader path skipped the game's alpha test, so the clear texels wrote depth and hid the eyeball.
  The FX epilogue (`psp_fx_manifest.cpp`) now runs the GE alpha test.
- Eyes that never blinked (Firion, the Emperor, Onion Knight, Cloud, Sephiroth, Zidane, Kuja, Tidus; Jecht's right
  eye): `face.rewrite_rig` matched only TexAnm groups named `left` / `right`, but retail also names them `EYE1` /
  `EYE2`, `EYE` / `COPY` or a single `EYE`. It now takes any eye group on the face texture (left first, at most two),
  maps every retail pattern cell by its name (DEFAULT/OPEN/ANGRY/SMILE and gaze names = open, CLOSE/SHUT, PAIN, DOWN;
  a BLINK's first cell is closed; others by the nearest named retail cell) onto four lid steps (open, half 50 %,
  pain 60 %, closed), and leaves other groups (Cloud's `WEP`, Vaan's `tue`) as they are. Two eye groups get a
  sheet each (`_01a`, and a copy `_01b` the build adds: the game finds `source:` by texture file name, extension
  ignored); one group gets both eyes in 512-wide cells. LIP points at a clear 32x32 spare cell. Log:
  `TexAnm rewritten: 0_EYE1 open/pain/closed, ...`.
- One eye half shut (Zidane's opening line, Firion): ANGRY was a lid step of its own (42 %), but retail's ANGRY and
  SMILE pictures move only the brow, and Zidane's second eye uses its open cell for ANGRY. Both are the open lid.
- NT cloth-bone parts (G1M mesh group cloth kind 2, e.g. Yuna's sleeve cords): a palette joint without the high bit
  is one of the part's own layer bones (`clothbone_N`, appended after the base skeleton), not a base bone. Read as a
  base bone it landed on a finger (bone_26 / bone_32), so the cords followed the hand and stretched across the body.
- Weapons (`Slots.loose_bones`): an NT weapon piece lying on a retail piece hung on its own bone (Squall's gunblade
  chain on `chain`) goes onto that bone.
- NT cloth-sim parts (G1M mesh group cloth kind 1, NUNO: Kain's traveller head-wrap tail, arm and hip cloth, CoD's
  and Terra's cloth): NT's own cloth sim moves them, so their skin weights (control-point data read as bones) sit on
  the head or body, and the loose-bone pass, which only took vertices NT weights to its extra bones, left them rigid.
  Now they take part whole (`prep.part_meshes` sets `m.cloth`; `_loose_weights(cloth=...)` gives them share 1), and
  in the chain pass they go onto the nearest retail swing segment even when a body bone is nearer (the tail lies on
  Kain's back). Log: `loose bones: N vertices of NT cloth-sim parts take part`.
  Tried and dropped (17 Dec): keeping vertices that lie on retail's body surface off the swing bones (for Terra's
  skirt, which takes part of her cape's chain behind her hips) pinned Firion's and Bartz's capes to the body; joining
  coincident (UV-seam) vertices into one piece merged lash cards out of the small-pieces-on-the-face test (stretched
  faces again); a piece going onto a chain only as a whole halved Gabranth's and Firion's cape chains.
- Regions (17 Dec, `_anchors` / `_retail_regions` / `_may_take`): a vertex takes only the loose bones of the body
  region it hangs from. Its region is that of the first canonical ancestor of the NT bone that swings it (head, an
  arm, a leg or the torso; clavicles and neck are torso); a retail bone's is that of its first core ancestor. A
  limb's piece takes only its own limb's bones (Jecht's pants hang on NT thigh twist bones and his feathers on a
  thigh chain: they had gone onto retail's hip cloth, so the leg moved out of them; Squall's pants tore at the thigh
  the same way). A head piece takes the head's bones and torso bones named `hair` / `turban` ('torso hair': Kain's
  turban tail and back hair hang from his chest), not the cape's (Terra's ponytail strands lay over her cape and
  took its bones). A torso piece takes any but the head's (Terra's cape on her ponytail's). A hip piece takes the
  hip's and the legs' (Tidus's chain hangs on `r_femur`), not the chest's: the Emperor's front tabard took his cape's
  edge bones `l/r_mant1a`, which his moves fling out wide, and flew apart in flat shards. A limb vertex inside a
  piece taken whole goes only when its own limb's retail vertices are within 4 x the vote distance. A piece left
  with both head and torso bones keeps its main region's (`_one_region`; log `... kept to one`).
- Capes (`_chain_weights`, `_smooth_cloth`): an NT cloth-sim vertex hung from the torso has no reach limit on the
  chain pass while a chain segment is nearer than the body (NT capes flare out behind at rest: Kain's traveller
  cape's lower half lay past the reach, stayed on the chest and tore off its top). A childless chain bone retail
  skins no vertex mostly to (weight > 0.3) gets no segment. A cloth piece goes on one family, the cape's bones or
  the turban's / hair's, chosen before its vertices are (v17; log `a cloth piece of N vertices kept to ...`): the
  middle of Kain's traveller cape lay nearest his turban tail's bone, `_one_region` gave it back to the chest, and
  `lean` turned only the rest, so it stood out as a box at his waist. Touches Kain's 3P, Firion, Cecil's 3P and the
  Emperor's 1P only; the other models come out byte for byte the same. Afterwards the weights of cloth-sim vertices on loose
  bones are averaged with their cloth neighbours' (4 passes, UV-seam copies as one; the body's weights stay out,
  or Kain's hip ran down his tail). Log `cloth weights smoothed: N vertices`. `NTMOD_NO_SMOOTH=1` skips it.
- Recipe `'hang'` (`_hang`): a part turned rigidly about its top (its vertex nearest the bone's head) to lie along
  retail's piece on that bone, then skinned to it, its top quarter (by height) fading from the weights of the mesh
  each vertex lies against (Kain's traveller turban tail, from his turban's knot: turned about `b_turban`'s head at
  his neck it slid off the knot). `'turn': False` keeps it as it lies (the Emperor's back hair on `b_hair2`; his
  front locks hang on `f_hair`, where retail's are).
- An NT cloth part hangs from the region most of its vertices do (Golbez's cape top lay on NT shoulder twist bones,
  counted as his arms', stayed on them and stuck out with them). On the chain pass an NT cloth piece half on loose
  bones goes whole, nearer body bones or not (Terra's alt sash tip stayed on her hip). Log `... taken whole`.
- Recipe `'retail_skin'` (parts): weighted as retail skins the place they lie, the 4 nearest retail vertices' blend
  (Tidus's right-thigh flap, NT cloth on his hips, took retail's 22-vertex chain off that thigh and swung off the leg).
- Recipe `'rigid'` (parts, or `{'part': N, 'bone': B}` for only its pieces mostly on B): each connected piece on its
  vertices' mean weights, so it moves solid (Jecht's pauldron bent with his arm in his idle; Tidus's thigh flap and the
  Emperor's tabard stretched). Log `rigid: ... N pieces`.
- Recipe `'anchor'` (part -> region): the region a part hangs from, for _may_take. An NT cloth part otherwise takes
  its majority region only when that is the torso, hip or head (Terra's alt sash, mostly on NT thigh bones, lost her
  hip sash bones r_cloth*).
- Recipe `'ride'` ({part: cloth part}): an ornament takes the weights at the closest point of the cloth it lies on;
  small pieces move rigidly (red Warrior of Light's beads sank into his apron, Ultimecia's hem fur floated).
- A weapon slot the retail model leaves empty (Exdeath 3P's hip sword, second weapons in the `_a` / `_w` files) stays
  empty.
- A cape that has its own lining must not be in `'double_sided'`: the two backs flicker in blocks (the Emperor's EX).
- NT gives hair cards their backs as a second set of parts, 1.5 mm off, which the recipes `drop`; `double_sided` makes ours. Noctis' suit has both sets in one part (the survey shows twice the triangles of his other outfits): `'own_backs': (part, ..)` keeps the fronts (`prep.fronts`). Without it each card is drawn four times in two shells, and the soft edges blend over each other.
- Recipe `'attach'` (parts): a part's top 15% fades from the weights of the mesh it touches (his cape, from his
  shoulder mantle). A vertex that lies on that mesh (under 1 mm) takes its weights unchanged.
- **Tops of hanging cloth** (`ntmod/tops.py`, every recipe but Golbez's `'wrap'`, 30 Dec): NT's cloth simulation pins a cape's upper edge under the mantle, hood or belt that
  covers it. 012's cape bones swung that edge away, 22 cm on Terra's third outfit, and the body showed between the two. A separate piece of cloth now takes the weights of what
  covers its top (or of what lies under it, where nothing does) and fades into its own over a quarter of its height. A cape that ends below the hem over it goes up to 2 cm under that hem (Gabranth's hood),
  and what stood above the edge on the cape's bones (Terra's collar wings and feathers) stays on the body. `'attach'` is the older, hand-picked form.
  Check: `python3 -m ntmod.tops MODEL.gmo...` ends with 1 where a top comes off by over 5 cm or `capes.py` hangs a cape that far below its top. Test: `test_nt_tops.py`.
- Recipe `'carry'` (NT bone -> canonical): moved by that bone's map in the fit (Golbez's pads, on NT's chest bone,
  rode the spine). Recipe `'chest_fit'`: torso vertices near each shoulder move by the gap between the spine-carried
  NT shoulder joint and retail's, fading over the neck-to-shoulder span (Golbez's shoulders sit ~9 cm higher on
  retail's chest; his own sank under his arms). An affine of the whole chest onto those points threw the long cape
  panels far out.
  Neither is used now: on Golbez they opened a gap between his shoulders and pads.
- Recipe `'girth'` (`{'Arm': 1.25, 'Shoulder': 1.25}`): the fit stretches each limb segment to the game skeleton's
  length and leaves its thickness; a segment stretched much (Vaan's upper arm 14%, the most of the cast) looks drawn out
  without it. Per package: his sleeved costumes do without (thicker sleeves pulled the cuffs open at the elbow).
- Recipe `'shoulders'`: skin and clothes within 10-18 cm of the shoulder joint weighted as retail skins that place
  (collarbone, `*_arm_help`). NT's shoulder bones all count as the upper arm, so a raised arm took the whole
  shoulder with it and looked long and thin at its root (Vaan's opening line, hands behind his head).
- Vaan's gauntlets (main costume) are half tubes, open along the inner arm, in NT and in 012 alike: nothing is missing.
- Recipe `'cutout'` (textures): drawn cut out by their alpha (CoD's body markings: opaque, their grey ground lay in
  blocks on her skin). `NTMOD_PARTS_DEBUG=1` logs each part's shader, texture and see-through share.
- `NTMOD_FIT_DUMP=X.npz` writes one file per fit (X.npz, X.1.npz ...), each with its package path (`pkg`).
- Position range (`charmod_gmo.widen_ranges`): a skin wider than the rig's range (a wing, a cape) widens it by the same scale
  on all three axes. The game reads the x scale for every axis: per-axis scales stretched the body off its bones (feet under
  the floor, hands off the weapon), while tools that decode each axis by its own scale showed nothing wrong.
- Recipe `'bone_map'` (`_bone_map`): an NT chain (the bone and all under it) onto one retail loose bone, faded in
  below that bone's head; for a strand inside a piece too big to go whole (Ultimecia's side strands, in her hair's
  one piece, nearer her chest than retail's `l_hair` / `r_hair`). Log `bone map: bone_420 -> l_hair, N vertices`.
  `'fade': 0` maps the whole share, with no pivot fade. It takes every part on that bone: with Golbez's cape top (NT's upper-arm twist
  bones) his sleeves went onto the pads too and shrank to a third when he raised an arm.
  `'front': 0.01` (`_over_front`): the strand is laid that far (m) in front of the chest and hangs from there. NT rests Ultimecia's strands 2 cm in front of her spine line, inside the body, whose
  surface is at 9 to 18 cm, and its cloth simulation over ten bones brings them out; 012 has one stiff bone each and its own strands lie at 14 to 19 cm. They went through collar and dress in every pose.
- Recipe `'cards'` (texture -> tint): other hair-shaded textures drawn as hair cards, cut out by their alpha.
  Jecht's beard (texture 0: fine strands) was drawn opaque, a black block. `cards`, `bone_map`, `tex_gain` and `pin`
  are per package: an outfit (`cast.OUTFIT`) gives its own (Jecht's 2p beard) or none.
- Weapon chains (`Slots.loose_bones`): after the vertex match, a piece touching a moved link takes its bone when it
  is the same size as a link or lies mostly nearest that bone, link by link. Jecht's had one link left on the hand
  (nearest the blade); Squall's lower links and charm lay past the end of retail's shorter chain.
  `NTMOD_WEP_DEBUG=1` logs each piece.

- Garland (23 Dec, replaces the 17 Dec note): NT's sword item is one weapon, 4.37 m to retail's 4.43 m: blade, a long
  shaft with vertices only at its two ends, and a red plume past the pommel. An earlier pass took the shaft's gap for a
  second blade and cut shaft and plume off, so his hand sat on the guard. Now slot step `('hold', slot, item, bone, hilt
  slot)` (`Slots.hold`) places the whole weapon by its grip point on the hand bone, blade in `slot`, the rest in the hilt
  slot; the shaft stays on the hand (`_held`), the plume on the chain bone. In his chain forms (`wep1`-`3`: 012's motions
  604A, 608A, 702A, 804A, 624B) `('rod', slot, 'chain')` repeats one link of NT's chain along each rod. NT's chain is in
  the body (submesh 0 of 1p1c, submesh 1 of 2p1c: 88 links, one bone each, all piled at one point): the body drops it
  (it floated by his hand) and `weapons['links']` `(package, G1M, submesh, bone)` takes one link (`g1m.strand`). Until 30 Dec
  the rods were NT's shaft stretched, which looked like bent black wire; the link alone also skips the metal darkening, for the same reason. `('like', a, b)` puts a where retail's a lies against b.
  When he splits it in two (wep6 right, wep7 left), NT's `w_one200_01` is the sword without the piece `w_one200_02` (version 20;
  before, the right hand kept the whole sword). Hilt slot False = the item's own hilt is left out (wep0 is drawn already).
  `metal` 0.8: NT's albedo is a pale silver that NT's metal shading darkens to gunmetal.
  `('fold', slot)` (`Slots.fold`): Garland's sword turns into an axe by folding between two chain bones (012's motions 601A, 622A, 700A, 806A: the last bone 97 degrees
  against the one before). NT's blade is one piece, so it is cut in two at its thinnest place near 012's cut, both ends closed, each part on its own bone. Test: `tools/test_nt_slots.py`.
- Golbez's EX Mode: `coil` winds an NT item along a path round the body (`tools/ntmod/coil.py`): NT's Shadow Dragon `w_for200_00`, head on his left
  shoulder, as in 012; NT itself has no wound pose. `hue` turns one colour range of the outfit into another (his gold lines purple). Both are recipe
  fields for an `ex` section (`hue`: span, new hue, picture numbers or None for all). `colours: '1p2c'` puts another NT colour set's pictures on an
  outfit; NT often numbers the pictures of a colour set anew, so they are matched part by part (`colours.decoder`). To film a burst: EX Mode for the player, then `exburst player` (`exburst cpu` is the foe's burst).
- EX Mode forms that NT has as an ordinary outfit or item (012's sections rendered beside NT's outfits, 28 Dec): Warrior of Light `3p1c` (012's
  second costume: `3p2c`), Garland `2p1c` (white cape), Exdeath `2p1c` (second costume `2p2c`), Firion `1p2c` / `2p2c`, Shantotto `1p3c`, Gabranth's
  helmet `w_dlc120_03` (`_04` is it broken). NT has nothing for Ultimecia's (mask, red horns, white wings) and Jecht's (Final Aeon):
  012's own body stays in that section (`save_skin`: only the sections in `ex`); until 30 Dec they fought in their normal NT body.

- 23 Dec, version 9 (all recipe keys):
  - Weapon pictures: 012 has fewer weapon textures than NT, and slots that share one all show the last picture written.
    `weapons['one_sheet']` packs the items' pictures on one shared sheet; an item with several pictures gets one by
    itself. The build log warns: `weapon slots ... share texture ...`.
  - `wear`: a G1M of another package worn on the body, or `(path, bone)` for an item made at that bone's origin.
  - `hard_wrist`: the glove cuff turns with the forearm, not the hand (Gabranth). `retail_skin` parts may be
    `(part, y0, y1)`: only the top, fading in from y0 to y1 (Garland's cape).
  - `hang` with `nt` and `chain` for a strap inside a bigger part (Cloud's Advent Children belt end).
  - Costumes without their own `tint` take the main costume's hair colour: give one when the hair differs (Edea: black).
  - Lashes keep 4 steps of soft alpha on the face sheet (`face.sheet_palette`); the mouth markers stay exact.
  - `cloth_smooth`: passes that smooth the weights of a recipe's cloth (default 4). Kuja's Trance skirt (`cloth` [13], 30)
    stretched into flat sheets between hip and cloth bones; Yuna's sleeve lining came through at the elbow (24).
  - An outfit gets `{}` for every key in `_PACKAGE_KEYS` it does not set: read such a key with `or default`.
  - EX forms in game: `train 5 1` (EX gauge full, needs PSPRECOMP_TRAINING=1), `tap R+SQUARE 250`, then part shots.
- 23 Dec, version 10:
  - The shut eye (`ntmod/lids.py`). The face animation swaps pictures and moves nothing, so NT's eye shells are replaced
    by a patch over each eye and half a centimetre round it, clear while the eye is open. Its picture is the face texture
    as it lies there, with the eye's paint (NT's dark rim) filled in from the skin around, so the lid has the skin's
    colour. The eye opening is where the eyeball shows from the front: the face mesh's own rim can lie tucked in behind
    the lids (Tifa: 1.65 cm against 2.4). The patch lies 1 mm over the eyeball and over the clear shell some eyes have on
    top (Zidane's is 4.4 cm high; it showed as white corners past the shut lid while pieces over 4 cm did not count).
  - The lash cards are in the model three times (`prep.close_lashes`): as NT has them, on the edge of a half shut lid and
    on a shut one's (no lower lashes there), turned 65 degrees at most and never into the skin. A cell is 64 rows of lid and three lash bands (`face.LASHES`), one of them
    shown. Upper lashes inside the hair mesh are found by their mirror image on the other eye (`build._lash_pairs`:
    Kefka, Cloud, Kuja, Cloud of Darkness, the Sage); left there they stayed up over the shut eye.
  - The eyelid texture's contents change with every blink, and shaders match a texture by its contents' id:
    `face.lid_ids` works out the id of every picture the animation can make, and the lids get one `lit/<mod>/lid<k>` draw
    with all of them. The shader leaves clear pixels alone.
  - The lids are drawn from texture-pack pictures of their own (`face.lid_pictures`, one per id, `install/textures/`): the
    game's size gives a half shut eye's lashes 14 rows, grey blocks close up. They are 2 times as wide and 8 times as high
    (`face.HD_LID`): at 4 x 4 the mip their width asks for blurred the lashes to bars. A band's picture lies one texel in from
    its edges, where the mesh samples it; drawn over the whole band, the lower lashes ended mid-strand. The lowered copies
    are 40 % shorter: NT's lashes point at the viewer, and full length on a lowered lid they were a black brush.
  - EX forms blink and move their mouths: their face sheets are named `_11a` / `_21a`, and only `_01a` was looked for.
  - The survey takes parts with equal vertex counts for copies and drops them, which also threw out things that are not:
    the red Ninja's face and mask, the Emperor's hair beads, a green lock of Cloud of Darkness' EX form, one of Kefka's
    and Squall's earrings. Check a new recipe's `drop` list: most of a real copy's vertices lie on a kept part.
  - `bind`: whole NT chains (wings, coat skirts) onto named retail bones, with folds (`build._bind`): Sephiroth's and
    Kefka's EX wings and coat were bound by nearness, half to the chest.
  - The palm (`build._palm`) is square to the knuckle row. From the thumb alone it was up to 51 degrees off, and every
    fighter's fingers curled slantwise.
  - EX Mode / second form sections are lit live like the main body, with their material map (`hd_ex<k>/1_mat.png`). Before,
    they had no normals and drew flat (every EX form, Cecil's Paladin).
  - `glow` in a form or outfit: light settings of its own (`hd_ex<k>/light.json`, docs/character-lighting.md). The Trances
    of Terra, Zidane and Kuja glow, each outfit in its own colour. NT's sparkles and light trails are not there.
  - Kain's spear hand: `grip['wrap']` = {hand: {axis (a point on the shaft and its direction at rest, GMO space), radius,
    motions {name: weight}, firm}} closes each finger round the shaft in the game's own grip poses, none of it inside, then
    the thumb (`build._wrap_hand`). `firm` False is a looser curl for his clawed glove. His cuff still gapes at the bent
    wrist; `hard_wrist` tore it wider.
  - Cloud's hands are closed round his hilt the same way, for the idle alone (with the guard and EX grips in the fit the
    fingers went through it in the idle); `wep` names the bone that carries the weapon when that is the
    other hand's. The rest pose there is the mesh's bind pose (`bind_worlds`): his bones by themselves stand otherwise.
    Squall's 2P hand stays open: his finger bone turns 10 degrees with the gunblade on his shoulder and 67 in a fight, so
    a hand closed for one goes through the grip in the other.
  - Black patches in hair with SSAO on were the runtime's (psp_screenfx.cpp): a fighter's hair cards occluded each other.
    A fighter now gets no occlusion from fighters, except with Character Shadows on Sharp.

## Cloth in motion: `ntmod/motion.py` (every recipe, 24 Dec)

A body can look right in the rest pose and tear as soon as it runs: Yuna's hem stuck to her legs, capes left half on the
body (Onion Knight, Cecil, Garland, Exdeath, Gabranth). The rig file holds the character's own motions, so the builder checks
them itself.

- `mend` (last step of `fit_body`): plays the rig's motions, finds the triangles whose edges stretch over 4 cm, and spreads
  the weights around them. Only cloth, hair and other loose bones are spread, never leg, arm, hand, head or foot bones
  (a first version spread the thighs and melted both legs together). Strips of one bone family within 3 cm move together.
  `NTMOD_NO_MEND=1` leaves it out; the log line is `mended: A torn triangles -> B`.
- `weld` (after `mend` and `settle`): border points at one place get one set of weights, so a border that two parts share stays shut in
  motion. Faces and hands keep theirs. Rigid and pinned parts (`rigid`, `pin`) are left out: they lie on the cloth. `mend` and `settle` do
  not bend them either.
- Check a built model: `python3 -m ntmod.motion --help` (from `tools/`). Compare with the retail file: retail's own cloth
  stretches too (Emperor, Sephiroth), so the count alone says little; look at the pictures of both.
- Needs `scipy.sparse.linalg` and up to 8 bones per vertex (`body.py` `limit=8`; 4 before).
- `lean` (just before `mend`): NT models capes blown back (Onion Knight's by about 40 degrees, Warrior of Light's 25), retail's
  hang straight at rest, and the game swings them from there, so NT's flew too high. A cape 8 to 75 degrees off is bent at its top
  to retail's line, seen from the side. Default: the `mant` bones; recipe `lean` names others (the Emperor's hair).
- Long hair modelled streaming out (Kuja) is first turned to hang as retail's with `repose`.

## Skin through clothes: `ntmod/layers.py` (every recipe, 24 Dec)

Vaan's vest and Lightning's armband and shirt back looked missing in game: skin stood out through them. NT moves helper
bones 012 lacks; the skin and the cloth on it were each folded onto 012's bones by themselves and parted in motion.

- `cover` finds, in NT's own shape, which layer lies on which (another part, same facing, within 3 cm). `settle` (after `mend`)
  gives both sides the same weights and spreads the change about 6 cm. Log: `layers: N contacts; through another in
  motion (over 2 mm): A -> B`. `NTMOD_NO_LAYERS=1` leaves it out. Test: `test_nt_layers.py`.
  Its search and its depth check run on the graphics card when there is one (`gpu.py`, `NTMOD_GPU=0` = never; test `test_nt_gpu.py`).
- Left alone: face, hair, lids, helmets, hands, pinned parts, left against right leg, and swinging cloth except a cape on its lining.
- The Emperor's `_805A`, `_806A` and `_809A` moves tear his whole body with or without it.
- A piece that floats off or streaks is usually on the wrong bone. An outfit model of its own with no bone lands on the hip (`pin` it:
  Ultimecia's headdress). Part numbers belong to one NT package: a form must not inherit them (`_PACKAGE_KEYS`; the Sage's robe rode on his hat).

## Weapon slots: who wears what (24 Dec)

- Slots with an equal retail mesh are copies: Firion's `wep10`-`16` are his hand weapons as he wears them. `('same', slot,
  original)` places the copy by retail's own move between the two. Fitting each by itself put a staff through his shoulder.
- A chain or tassel hangs on its own retail bone; NT's goes on it, turned to retail's rest direction, and is left out when
  the weapon's length is matched.
- An EX form whose retail weapons differ in size gets NT's fitted for itself (log: `form 1: its own weapons`); one with other weapons lists
  them: `weapons['forms'] = {section: slot steps}` (Onion Knight's Ninja and Sage, Cecil's Paladin). NT keeps a form's or a set's weapons
  under other names: `w_for101_01`, `w_thr102_04`, `w_for100_00_2p1c` (alternate designs). Compare shapes before saying NT has none.
- NT has no EX gloves for Tifa, no separate wings for Kefka: Tifa and Kefka have no `weapons` entry, so retail's stay.
- NT has no Lion Heart or Caladbolg either (Squall and Tidus `wep1`, their EX weapons): no slot for it, so retail's stays, and `weapon_hd` leaves
  pictures that are still retail's alone. Cloud's Ultima Weapon is NT's `w_sev100_00_3p1c`.
- **Each outfit's own weapon** (version 27): where retail's outfits carry different weapons, `weapons['costumes'] = {'3p': {items, slots, forms}}` (`weapon_sets`) gives
  the nearest NT design (Kain, Cecil, Garland, the Emperor, Warrior of Light's shields, Terra, Bartz, Cloud, Shantotto). Outfits whose retail weapon has the same shape keep the default.
- **Safer Sephiroth** (version 39; Style 3): NT's pearl shader shows him far lighter than his pictures (ivory skin, white hair and rings, lilac cloud), so his
  textures get a `tex_gain` per channel (three numbers; a texel that would clip is scaled down whole, so no hue shift). His hair already has its back
  faces: only the lashes stay in `double_sided`. His sword is NT's 5p1c (white and gold); `weapons['gain']` brightens its pictures and `weapons['shine']` is the share of
  its metal map that stays. He keeps this body in EX Mode (`COSTUMES['sev200']['3p']` has looks 0 and 1).
- **Slots that stay retail's on a texture an NT weapon needs** (`('retail', slot)`, `_beside`): NT's picture in the upper half of the sheet, retail's in the lower, one sheet per outfit.
  Vaan: NT has only the first of his 18 weapons, and `wep14`-`16` share its texture.
- The fit tries both ends and two rolls and takes the nearest shape. On a weapon with a blade at each end, or a guard of two sides,
  the scores nearly tie and the wrong one can win (Kain's spear was upside down, Gabranth's joined swords end for end, Cecil's lance had
  its tassel on top): `('fit', slot, item, (end for end, 0 or 180))` gives the way. Compare each new weapon with retail's in one view.
- Exdeath's `wep1` is the ornament on his hip, not a sword: `empty`, NT's body wears its own.
- Bartz fights with his friends' weapons: the recipe reads theirs. `wep16` / `wep17` are his EX cape: hidden (`empty`) where
  NT's body wears one, retail's in the 2nd costume (`weapons['keep']`). A slot
  whose picture a kept part also shows moves to a material only weapons use (`weapons.weapon_spec`).

## Unfinished: eht110 (Laguna slot)

NT has no Laguna: he is one of the three veterans NT left out. NT's `character/p_eht110_*` packages are Rinoa, three outfits (all rendered 24 Dec):

- `1p`: her blue duster (texture 0) over a black top and blue skirt (texture 4). An older note here called texture 4 a Galbadian soldier
  uniform: it is not. `2p`: the white dress. `3p`: a tan coat with a star badge, blonde hair. All with the wings.
- The index also names weapons and effects for outfits 4 and 5 (`w_eht110_00_4p1c`, `e_eht1104p1c`), but no body: her Galbadian look is not
  in these files, so it cannot be put on Laguna.

The recipe (`cast.py` CAST['eht110'], survey draft) is kept but removed from the cast (`del CAST['eht110']`), so 012's Laguna stays retail.

## On a phone: the pictures as ASTC (26 Dec)
The NT pictures are 1024x2048 up to 4096x8192 PNGs. A phone unpacked each to 8-134 MB and uploaded it whole, which stalled the first second of a fight
(RP6: 100-350 ms at t = 0.2 to 0.45 s). As `.astc` with mip levels they go to the GPU as they are, about an eighth of the memory. Per mod:
`python3 tools/texpack_astc.py --astcenc .../astcenc-avx2 MOD/install/textures OUT` (all 27 models: 1082 pictures, 4 minutes on 12 cores, every one 6x6 at 40 dB or more),
then replace the phone's `mods/<mod>/install/textures` by OUT. Take the PNGs away: a `.png` beside an `.astc` of the same id wins.
Not for PCs or the Deck: their GPUs have no ASTC and would unpack it on the CPU. *Settings > Mods > Share Mods* does all of this by itself: a phone that
receives a mod makes the ASTC files as they arrive (`psp_astc_encode`, the same 40 dB rule; `loose-file-mods.md`).
Same app, same fight on the RP6: with PNGs stalls of 194, 373 and 174 ms at t = 0.24 / 0.38 / 0.51 s, with ASTC none after t = 0.24 s.
The first frames of a 3v3 fight are the first draw of the new fighters (26 Dec, 28 and 11 against 9 and 22):
- RP6: t = 0.01 s about 290 -> 140-180 ms, t = 0.11 s about 280 -> 205-250 ms. Deck: t = 0.01 s 203-225 -> 158-166 ms.
- What is prepared at start instead (`runtime/src/vk/vkgl_core.cpp`): the ray tracing driver is warmed (`RtAccel::warm_driver`), the scene buffers get
  the largest size seen so far (`rt_sizes_<id>.txt` in the shader cache, phones and the Deck), and a thread keeps 96 MB of GPU memory spare
  (`PSPRECOMP_VK_NOSPARE=1` turns that off). A big model's vertices are unpacked by several threads (`psp_par_for`; 65 -> 35 ms on the RP6,
  but the frame there is not shorter for it: 217 ms before, 230 ms after, 6 fights each).
- The partner's model file is read ahead of the fight (`psp_io_readahead`): from the Deck's SD card its 28 MB took 198 ms in the frame.
- No draw waits for the stand-in files any more (`psp_model_lod.cpp`): the first fighter drawn waited for the thread that reads the tables of all 228 `.lod`
  files; until they are read the full model is drawn. The commit (18fd9da7) and the code comment call this the cause of an 11 s stall seen on the Deck.
  That is not proven: the stall came in a few runs on 26 Dec, with builds from before and after PR #262. In the 11 s run the disk was very slow (170 ms for a 60 KB picture)
  and the render thread was asleep on a lock just before the first stand-in is placed. A cold disk cache, a disk held to 60 reads per
  second and 24 readers beside the game did not bring it back in 14 runs. If it returns, look at who holds a lock then.
- With `rollback-solid` merged (7a3ea986, branch `rp6-ntm3`): RP6 9.8 ms per frame in the 3v3 (10.7 before), t = 0.01 s 128-155 ms, the second one (now t = 0.17 s)
  208-265 ms. Deck 11.6 ms per frame, t = 0.01 s 235-255 ms, t = 0.04 s 93-113 ms. The Deck's first frame is longer than before the merge: the pictures of raised
  surfaces are made smaller on the draw thread (`psp_relief_shrink`, 20 ms before it was sped up).
- One new fighter per frame (44caa75d, `psp_model_lod_draw`): the vs shot of a 3v3 brings four partners in at once. Now one new model per frame is drawn
  in full; the others are left out of their very first frame and are stand-ins until their turn (at most three frames in all). RP6, longest frame there:
  218-248 -> 54-66 ms (59 ms in the final app; the longest of the frames right after it 64-93 ms, before 60-71). Leaving a fighter out of its first frame is
  needed: a stand-in cannot be posed before all bones have come by with its draws, so without that the full model was drawn after all and nothing was won.
  On screen: a distant partner is the simple model for one or two pictures. `PSPRECOMP_MODEL_LOD_ONE_NEW=0` = all at once. Off with "Simple When Far" off.
  Deck, three fights each: t = 0.01 s 249 -> 226 ms, but t = 0.04 s 106 -> 126 ms: the same work in two frames, no gain worth naming.
- Left on the RP6: t = 0.01 s, 120-145 ms (one new NT fighter there, so nothing to spread).

## Body fixes of version 29

- `_tuck` (all): neck skin under a collar or scarf goes with the cloth over it (Vaan, Squall: the neck came through).
- `fit.pad` (all): colours are spread outside the UV islands; NT's dark fill there was filtered in and drew a seam on arms (Cloud).
- `covered` {part: (bone, height)}: skin always under clothes isn't drawn (Tidus's thigh); with a third value only up to that height (the chest under Noctis' shirt and waistcoat, seen beside the lapel when he raised an arm). `plug` [(part, height)]: a lid on an open armour rim (Exdeath's shoulder and chest).

## Voices and portraits (30 Dec)

- **Battle voices** (`ntmod/voices.py`; `python3 -m ntmod.voices NT_FOLDER DISC OUT_FOLDER [CODE ...]`, 20 s for all): the fighter's voice bank and its assist bank
  with NT's clips in **every** slot. NT numbers a fighter's clips the same way for everyone (list in the file's head); a slot of 012 gets its role from the
  scripts whose timelines play it (`voice` event 0x0315 = bank id * 100 + slot). Slots no timeline names are the program's own: 0 and 1 (the smallest hurts),
  the defeat (`KO`, found by ear), the lines of EX Mode and of a counter. NT has fewer lines than 012 has slots, so some come back; repeated clips share their data.
  Banks stay at the disc's largest size (300 KB, assist 60 KB), the rate follows from that (15 to 42 kHz).
  The 81-87 of NT (calls to a summon) are not used. The long streamed quotes of 012 (`xx_battle_NN.at3`) stay: NT has no match, its scenes bring their own lines.
- **Which line where**: length and role alone put whole lines of NT on grunts of 012. `ntmod/voice_choices.json` ({code: {slot: NT's clip number, or null = 012's own stays}}) goes before the automatic
  pick; it was made from what the clips say. To correct it by ear: `python3 -m ntmod.voice_page NT_FOLDER DISC TALK_FOLDER` writes a page (index.html) with every slot, its 012 clip and NT's
  candidates; Save gives a new `voice_choices.json`. Picks stay in the browser per version of that file (`D.key`), so a new file isn't hidden by old picks. The page plays the games' own clips: a local file, never publish it.
  - The user picked for the first six (Warrior of Light to Cloud of Darkness) and wants the others as strict (30 Dec): NT's are the hurts, falls, defeat, jump, dodge and dash cries of about the
    same length, and lines that say nearly the same. Cries in attacks and lines that only fit roughly are 012's. How alike two cries sound (mel distance) did not tell the user's yes from no.
    172 slots of NT's instead of 391 for those 21. An assist bank without a clip of NT's isn't written.
  - The assist's bank follows the same picks (`same_clip`: the disc has the same clip there, moved or at a lower rate); its lines without a match stay 012's.
- Japanese: `<mod>/voice_jp/voice/en/battle/`, served first while the game's voice setting is Japanese (hooks_io.cpp `nt_voices`; the folder of any mod, NT or not).
  Slots that keep 012's clip take the Japanese one from the player's voice pack (`voice_jp` beside the disc folder, or `NTMOD_VOICE_JP`); without a pack they are English and the tool warns.
  Packs extracted by an old `jp_audio.py` lack `voice_p_for100_00.scd` and `voice_p_gst200_a_00.scd` (their CRCs are also pictures'): run it again.
- A loose bank of a moves mod (Bartz) keeps only the clips it ADDS in empty slots, over NT's bank (`merge_voice_bank`).
- **Portraits** (`ntmod/portraits.py`): 8 pictures per fighter in `install/textures/`, shown with HD textures on. Upscale packs have the same ids, and a mod's
  picture wins over the applied pack (`psp_texpack_set_mod_dirs_provider`; before, only players without a pack saw NT's portraits). Test with a pack on. `nt_mod.py extras` puts both into a built mod.
  The select picture (`chara2`) is used on two screens: Player Select shows columns 0-220, the battle setup screen 87-256 on the left side and 0-197 on the right. So the face goes at column 142, about where
  012's are (122 cut the left fighter off, 31 Dec).
  - All come from `icon_chr_p_<code>_<outfit>p1c` (360 x 676, NT's close view, cut off at the sides and top). `whole()` adds what is cut off: shape and light from `load_stl` (the same
    picture, one colour; `clean()` takes out its 9 px dot grid and its edge fades), colours from `img_p` (eight fighters have it) or carried on from the close view. So a part that is only
    in load_stl can have a guessed colour (Onion Knight's sword, Kefka's wing).
  - Thrown out by the user (30 Dec), don't bring back: `img_form` (whole figure, but another pose and further away) and an AI upscaler.
  - What the game shows of a slot (test cards): fight 128 x 128, columns 29.. on the left side and ..104 on the right, rows 0-109; select 256 x 256, columns 0-220 (0-48 fading), rows 0-235.
    The grid tile's rows from 50 are the frame's colours: 012's stay, or the frames vanish.

## Colours: NT's second and third colour of every outfit (`ntmod/colours.py`, `runtime/nt_colours.cpp`)

- **Picking**: in the character selection the LOOK button goes through the colours of an outfit, then to the next look. A small "Colour" label at the lower left shows the
  shades of each and marks the one on. One pick per fighter, kept in `settings.ini` (`nt_colours_picked`: `11 six100_1p1 2,..`); the others are in their first colour.
- **A colour is only a picture.** The body's atlas is painted again from the other colour's pictures (`build.paint`: `fit_body` up to the atlas, no fit) and the runtime draws it
  in place of the first one (`psp_texpack_set_stand_ins`). Model, cloth, ropes, stances, scenes, faces, lips, LOD, lighting and assist are the ones that are there, so they all go
  with every colour. A Skin per colour was not taken: 27 fighters x 6 and their assists pass the 195 rows, an NT model passes a skin's 3 MB, and saves, replays and
  online play would carry the number. The player's own 8 skins stay free, and the limit of 8 has no part in it
  (checked with Cloud and 8 skins on: three colours, then the skins one by one, then the first look again).
- **What keeps the first colour**: portraits and face icons (NT has none for colours 2 and 3), weapons (NT's have no colours of their own, except the helmet Gabranth `wear`s, which
  changes), the shine and normal maps in the lighting files (some colours have others: not used), an EX form NT has no colour for.
- **Parts and pictures**: NT numbers the pictures of a colour anew and cuts some parts differently, so `match()` pairs them by part, else by place **with the same UVs** (by place alone,
  Cecil's hair and Squall's fur got shreds of other strands). `_copy()` draws the triangles whose UVs moved. Where cards that share a place in the picture have two pictures in another
  colour, the one that more of them use wins; Squall 1p2c gives each lock of fur one of eight shades, ours is their mean (`FUR`). `recipe['colours']` (an EX form in the outfit's second colour) uses the same code; such a form goes on from its own colour (2, 3, 1). The recipe's `hue` is
  off for the other colours; hair tints follow NT's hair shader (`v2ndRefColor`), which changes for Kefka 1p3c, Onion Knight 1p2c and Emperor 1p2c / 3c.
- **A look NT has in one colour only** can get colours of our own: the recipe's `dyes` (`{colour: {picture: (gain, box)}}`, `prep.dye`) multiply the cloth on NT's pictures. Noctis' black suit (4p): wine red and pale grey, after his outfits 3 and 2; shirt, tie, shoes and skin stay. NT's own colour wins where there is one.
- **Files**: `install/textures/<id>.png` and `install/nt_colours.txt` in the fighter's mod folder. Looks in the same NT outfit share a picture.
- **Cost**: 159 pictures for 27 fighters, 11 MB a colour, 1.8 GB in all (17 MB Ultimecia .. 132 MB Shantotto); about 20 minutes on a desktop, three fighters at a time, 1.5 GB of memory each. Drawing costs nothing: one picture instead of another.
- **Installer**: "All outfit colours" (`nt_colours`, off by default because of the size) runs `nt_mod.py colours` after the fighters; it needs no rebuild of them, goes on where it stopped,
  and `--off` takes the pictures out. `mods/.nt_colours` says that it was chosen: a fighter that an update built again gets its colours back (`--if-outdated`).
- **Other players, replays, ghosts** see the look in its first colour; nothing of the pick leaves this computer. On this computer two fighters in the same outfit wear the same colour
  (the picture is shared), also the opponent.
- **HD Textures must be on** (without them NT bodies show their small built-in picture, which is the first colour's).
- **Phone**: the pictures are ordinary `<id>.png`; the converter for phones makes `.astc` of them like of the others, and `nt_colours.txt` goes along. No other change.
- **Not in NT**: Lightning 3p colours 2 and 3 (package missing); Squall 2p and Ultimecia 2p (only a skeleton in the package); the Trances of Zidane, Kuja and Terra. They keep their first colour
- Tests: `tools/test_nt_colours.py`, `tests/run_nt_colours_test.sh`, `test_tex_pack_ppsspp` (stand-ins), `setup/tests/test_install.cpp`. `PSPRECOMP_TEST_NT_COLOURS="11 six100_1p1 2"` picks
  for a test; log `[NTCOLOURS]`.

## In the installer

- Extra `nt_models` (`setup/extras.cpp`): `nt_mod.py install`, then, with its choice "NT music" (`nt_music`, on by default), `nt_mod.py music` -> `mods/nt-music`
  (docs/audio.md "NT music"). Off: `music --off`. An app update runs `music --if-outdated`, so installs from before get it.
- The choice "NT stages and skies" (`nt_stages`, on by default) works the same way: `nt_mod.py stages` -> `mods/nt-stages`, `mods/nt-sky` ([nt-stages.md](nt-stages.md)).
- Fighters 012 has not (`ADDED`) come with the same extra: character-mods.md "Added fighters", nt-fighter-guide.md "In the installer".
- **The music needs `ffmpeg` and `atracdenc`**. The Linux and Windows releases carry both in `toolchain/bin` (`toolchain/music_tools.py`: built by
  `build_bundle.py` from the sources in `versions.json` `music_tools`; FFmpeg LGPL with only what `ntmod/music.py` uses, so a new option there needs a flag
  there too). `music.programs()` takes those first, then `$ATRACDENC` / PATH; if neither is there (macOS, a removed file) a note says so.
  Their AT3 are not byte-equal to ones made with a desktop's ffmpeg (other version, no asm): same size, length and loudness, the decodes 46 dB or more apart from noise.
- **Nothing is left out unseen**: a part of a fighter that fails (`extras()` prints `WARNING: <part>: ...`) and the missing music are `NOTE:` lines, which the
  installer shows on its last page.
- A release carries `tools/ntmod/*.py` **and `*.json`** (`release/assemble.py` `game_keep`): without `voice_choices.json` the voices are the automatic pick, silently.
- To check the installer end to end without building the game: a release folder as `assemble.py` lays it out, with stand-ins for `setup_from_iso.py` (links `disc0`)
  and `psp_build.py` (writes an empty `build/psprecomp_runtime`), then `DissidiaRecomp --root R --headless --iso /dev/null --dir W --extra hd_textures=0
  --extra nt_models=1 --extra nt_fighters=tidus,golbez` with its own `HOME`. The mods equal those of `nt_mod.py install --recipe` but for `mod.json`'s NT path.

## Lips, NT idles and NT moves (30 Dec)

- **Lips** (`mouth.scene_lips`, `lip_table`): the scenes' mouth follows NT's lip animation, which NT has twice: `Event_<x>_Motion.motpack` (Japanese) and `..._Motion_ENG.motpack`,
  nothing but the mouth bones differs. Up to 8 more mouth shapes (`lip0`..) per model and a shape per frame, 30 a second, behind the sounds in `p_<code>.sounds` ("NTLP").
  Only spoken lines open the mouth (`mouth.spoken`, from the loudness of the voice clips): NT's own lips also move on breaths and between lines. Test: `tools/test_nt_lips.py`.
  The shape is set per fighter, not per side (`psp_draw_variant_speak`), so of two of one fighter the one on the screen decides (`nt_sounds_step`); a side that is silent never shuts the other's mouth. Test in the game: `tools/test_nt_mirror_lips.py`.
  Each shape is in the normal and the EX Mode body, up to 0.7 MB together (beards count): `cast.LIPS_OF` lowers the number where a model passed the game's 19 MiB
  (30 Dec: Gabranth's three outfits, Jecht 2p, Sephiroth 3p; the game then shows the retail model without NT scenes). `nt_mod.py install` prints the builder's WARNING lines.
  The game picks the shape by motion time (`nt_sounds_step` -> `psp_draw_variant_speak`). Offline only, like NT's voices.
  Outfits 012 has no face sheet for (`.face` flag 2, no blinking: Jecht 2p, Kain 2p, Squall 2p, Ultimecia 3p, three EX bodies) speak too: only the game's own shape is left out for them.
- **When a line starts**: a sound's record has a wait in ms at +0x74 (`sound.delay`): 0.2 to 5 s on scene voices, none on effects. Before 30 Dec all victory and defeat lines came too early.
- **NT's run, landing, dash and recovery, only drawn** (`poses.MOVES`, in the same file; user's wish of 30 Dec, "should not change hitboxes or anything gameplay"):
  012's scripts 2 run (010A, NT 010B), 102 landing (022A), 200 and 203 dash (051A, NT 051B), 300, 822 and 3000 recovery (170A).
  - **012's own stay** (user, 31 Dec): all dodges (400, 410, 440, 460; NT's 110A, 111A, 130A are low lunges, 012's are flips on a high way: NT's body on 012's way looked wrong, Kain's most), and the walk of
    Exdeath and Ultimecia (`poses.OWN`: NT has them glide, 012 walk). Jump, fall and air hop were never in the files (012's motions of them do not start at frame 0) and are the same in both games.
  - A loop goes round as often as comes nearest to NT's speed (`looped`): once for each of 012's was 0.4 of it in Kuja's run and half in the Emperor's and Yuna's dash.
  - A frame for each of 012's: own speed first, both end together (`pace`); loops start where the limbs are nearest (`looped`). In the air the hips stay where 012 has them. At each change he eases out of the pose last drawn (`NtMoveState`).
  - A bone without a parent is written as what it is off 012's (`off_own`). Written with its full height he landed 1 m above the floor.
  - Proof that a fight stays the same: a Battle Replay (Kuja, Ultimecia; 5565 ticks, 78 changes of move) recorded with `PSPRECOMP_SPECTATE_RECORD` with the poses on and off: place, facing, script, HP, bravery and
    gauges of both the same in every tick, projectiles and result too. Compare the parsed tick records: events are sent again by the clock, so two equal runs differ as files.
- **NT's idle, only drawn** (`ntmod/poses.py` -> `p_<code>_<costume>.poses`, `runtime/nt_poses.*`; a file for each outfit: with one for 1p alone Tidus, who comes in his 3p, showed 012's): NT's 000A.
  `FUN_0886ACCC(model)` draws a fighter, `FUN_0886ADBC` his see-through parts: for the call the bones (libgmo bone +0x80, seen from the fighter's place) stand as in NT, then the
  game's come back, so hits, replays and online matches do not see it. Bones without an NT pose (cloth, hair) go along with their parent.
  - Made where the limbs are over 10 cm apart from 012's loop, whatever moment each starts at (`apart`): Garland 74, Gabranth 56, Kuja 32, Tidus 26, Kefka 23, Terra and Golbez 15,
    Jecht 12, Ultimecia 11; The others (3 to 7, Vaan 4) have the same stance in both games: no file.
  - **Into and out of attacks**: 012's own body leads. The file has the places of the limbs in 012's stance ("STND"); the nearer the game's bones are to it (all from 6 cm, none from 30),
    the more of NT's stance is drawn, at most 1/8 a tick (`settled`, `NtPoseState::step`). Switched by the script instead, he first came to rest in 012's stance, then swung over in 0.2 s.
    After one of NT's own attacks (script 10000 and up) the pose drawn last goes straight into NT's stance (`NtMoveState::rest`): 012's own stance was drawn for a quarter of a second in between, a flinch.
    Getting up from the floor (scripts 702, 752) 012's body comes near its stance only in the last fifth, and he swung over in 0.3 s: there NT's stance comes in with the motion's own time, from 40 % of it to the end (`nt_getting_up`), about 1.2 s.
  - **EX Mode**: 19 fighters have a second body with its own bones. The model object has an entry of 16 bytes per body from +0x04 (its libgmo model at +8), and +0x84 points at the one in use:
    `nt_body`. `+0x0C` is always the first body's model, so a pose written there was not seen in EX Mode.
  - **Weapons in the hand** (recipe `idle_shows`): Terra holds her sword while standing in NT, 012 shows it in attacks only (Vaan too, but the user wants his hands empty, 30 Dec). The file names the parts ("SHOW": bone numbers), `nt_parts`
    (camera.cpp) shows them while NT's stance is at least half in. All 27 compared: no other fighter holds something 012 hides (Bartz's hands are empty in both).
  - Weapon parts with bones of their own keep 012's motion (`PARTS`): NT's clip parks them under the floor. So do Cloud of Darkness's tentacles, which are 012's: NT's clips stretched them to slabs. Kuja's orbs (`free`) don't even go along with his body: 012 draws their white glow at its own place
    for them, and the user saw five balls beside five glows. Written as no turn at all (0 0 0 0).
  - **Kuja's orbs**: three of fire, two of ice (`e_nin200` pictures 93 and 101). 012's glow (effect HOLLY_GLOW, bound to his idle) covers a ball whole: `ntmod/glow.py` puts a rim in place of its picture. The Holy balls he throws use the same one.
  - NT's fight motions (`p_<code>_mot_00.gapk`; both Cecils: for100) run at 60 or 120 frames a second, those of the scenes at 30. `mot_10` has emotes and the same idle.
  - Shared attacks were tried the same way and dropped (user, 30 Dec): they are the same moves, under 20 cm apart. `warp` stays for the summons.
  - **An attack with NT's motion** (`ATTACKS`, Kefka's Hyperdrive): 012's motion -> pieces of NT's clips (first frame, last frame, ticks), blended over 10 ticks. NT's fight clips have 60 frames
    a second: a frame a tick is NT's speed. 012 splits a move that charges into two motions (`_701A` while the button is held, 60 ticks at least; then `_702A`, the shot), NT does too (731A, 731B): map each to its own.
    Only drawn: hits and timing stay 012's. 012's effects follow 012's bones, not the drawn ones: one on a hand hangs beside him. Hyperdrive's hand sparks do; they stay, because `bone_effect` takes the same record (8888, bit 0) for every right-hand glow he has, so hiding it there would hide it in his other moves.
  - The slot fighters and every tag partner (`nt_actor`, `camera.cpp`: sides 0 and 1, from 3 on the partners), no assists. `PSPRECOMP_NT_POSES=0` turns it off. `python3 -m ntmod.poses NT_FOLDER DISC MOD_FOLDER`; the installer makes them (`nt_mod.py` `extras`).
  - **Bake them again after every build of the model**: with another number of bones the game leaves the file out, silently (30 Dec: Garland, Jecht, Kuja, Terra). In the log a stance that runs has "[NTPOSES] side 0: pose -1 -> 0" (`PSPRECOMP_NT_SCENES_LOG=1`).

## Capes as real cloth (30 Dec)

Part of the build (`nt_mod.py` `extras`).

`python3 -m ntmod.cloth NT_FOLDER DISC MOD_FOLDER` writes `p_<code>_<c>.cloth` next to each built model with a cape: the sheet of `drape.py` (its rest shape, what
holds its top, the bones it moves) and points of the body's skin. `runtime/nt_cloth.cpp` steps that cloth once a tick (3 steps, 6 rounds each) in the
fighter's own space and `nt_draw` in `camera.cpp` puts it on the cape's bones only while the fighter is drawn: 012's springs, hits, replays and online matches
never see it. The fighter's speed comes in as wind (0.6 of it, at most 15 m/s), a turn as a lag of 0.4. No point of a cape swings more than 70 degrees from where it hangs on
his back (`kSwing`, an angle: as a distance a folded cape still got over the head): a landing threw it up there, and Kain's came down on his shoulder and stayed. NT's own scenes keep the capes baked in their motions.

- **A move that begins** (jump, dodge, attack) turns his back up to 70 degrees in one step, right through the cape; what was then over 20 cm inside stayed there for 0.1 to 0.4 s, a hole with his armour
  in it (up to 32 % of the cape seen from behind: Warrior of Light; Gabranth 28, Exdeath 10; Gabranth keeps a sliver of neck armour for 0.2 s). `step` keeps the point of the skin next to each point of the cloth (`by`, `skin`, `off`): where that goes through
  the cloth (`kJump`, `kThrough`), the cape goes along with it. Off for Golbez (`follows`), whose wrapped cape gains nothing. Costs 0.01 to 0.04 ms a tick. To look at such a hole, film from
  behind while the move starts: 0.1 s later it is gone.

- The cloth stops at the ground (height 0), except in an EX Burst (scripts 8000 to 8699): there the pair floats with the hips at 0, and a floor laid the coat flat at the waist (`ground`). A cut that moves
  him more than 1 m in a step (`kLeap`) hangs the cloth anew.
- `PSPRECOMP_NT_CLOTH=0` turns it off, `PSPRECOMP_NT_CLOTH_LOG=1` prints the time it takes: 0.2 ms a tick for the Warrior of Light (5 x 10 points, 1364 of
  the skin), 0.5 ms for Golbez (9 x 7, 4389) on the desktop, 10 to 34 ms once when it is first hung. `test_nt_cloth` alone, a tick (30 Dec): RP6 0.06 (Bartz) to 0.43 ms
  (Garland, 17 x 10) on its fastest core, 1.6 times that on the next ones; Deck 0.18 to 1.2 ms.
- The slot fighters and the tag partners, not assists. Settings > Mods has a switch (loose-file-mods.md, "NT's drawn extras").
- 14 fighters have a cape (`bake` finds it by itself): Bartz, Cloud of Darkness, Emperor, Exdeath, Firion, Gabranth, Garland, Golbez, Kain, Kefka, Lightning, Onion Knight, Terra,
  Warrior of Light. Filmed in run, jumps, dodges, dash and an attack: none left out. `'cloth': False` in a recipe leaves one out.
- Seen: bits of the Warrior of Light's leg armour come through at the start of a side dash.
- What hangs on the fighter under the cape (Exdeath's sash, the Emperor's cloths, Kain's tail) is in that skin on the bones the built model has it on (`cloth.swung`). NT's own weights put it on
  the hips: it stood still in there while 012 swung the drawn piece out through the cape. In the scenes (`drape.py`) it is still on the hips.
- Test: `tests/run_nt_cloth_test.sh` (give it a real `.cloth` file to time it).

## What hangs on a weapon (30 Dec)

Tidus's tassel was stiff and spun about while he stood. Stiff: NT has 9 bones in it, 012 one. Spinning: 012's springs turn that bone for the hand of 012's own motion; under NT's stance
(`.poses`) another hand is drawn. The same held for all 11 fighters with a sprung piece on a weapon.

- `joints.strands` gives a strand from 15 cm on joints of its own (`strand<k>_<nn>`, one every 8 cm, at most 8) under 012's bone, while there is room: 100 bones from the waist up,
  128 in the model with the scenes' effects; the longest strand first (Bartz's six copied weapons do not all fit). They are in 012's own models too, without skin, as the finger joints are.
- `ntmod/strands.py` (part of the build, `extras`) writes `p_<code>_<c>.strands`; `NtStrands` in `runtime/nt_cloth.cpp` hangs each as a rope from the hand that is drawn, in fights and in
  NT's scenes. Its twist is carried on from step to step, so it cannot flip where the handle points up. `PSPRECOMP_NT_CLOTH=0` turns it off with the capes.
- Not in assists (there it stays straight behind 012's bone). Kain's l_wep_acc has nothing of NT's on it. Not measured on a handheld.
- Test: `tests/run_nt_cloth_test.sh`, `tools/test_nt_mod.py`.

## Summons in fights (30 Dec)

Part of the build (`nt_mod.py` `extras`).

`python3 -m ntmod.creature NT_FOLDER DISC MOD_FOLDER` for Golbez and Yuna. Drawn only, no new hits.

- **Golbez**: the Shadow Dragon is in his model since the scenes, at size 0. NT's fights have motions for it (`p_for200_item_00_mot_00.gapk`), numbered as his own
  attacks with the dragon (601A ..), seen from its head, which hangs on NT's bone 57 of Golbez. -> `p_for200_<c>.summon`, the format of `.poses` with places from the
  fighter's own place (`NtPoses::show`): a turn as long as the bone is big (0: not there) and the bones' own places, with their rest places in `PIVO`. A matrix's place
  is up to 7 m from its bone, so the pictures between two frames were off by a lever's length.
  - `STRIKES` (`creature.py`) says which NT attack goes with which of 012's and which of its frames with which tick (both 60 a second): NT's own pace, NT's strike on 012's
    hit (the timeline's events 0x200, 0x743 and 0x204). Until 30 Dec the attack with the nearest limbs was stretched evenly over all of 012's, recovery too: the strike came up to a
    second after the hit. NT's attacks in the air have the hips at 0, not at 1.5 m: the dragon is put where the hips are, else it lies on the floor.
  - Coming and going: NT pulls the body out to kilometres or pushes it together to half, or leaves it standing stiff at the end, and hides that. The bones less than 8 m off
    were drawn: a stiff piece at the picture's edge at the start and end of most attacks. Now the body keeps its length on the way it lies (`drawn`), comes out of the end of its tail
    and goes into the place of its snout in 12 ticks each. `faults` stops the build when it is in pieces, torn, jumps, or is there in the first or last frame.
  - An attack cut short: it shrinks into its snout in 8 ticks (`NtPoseState`), then the next one begins; every clip leaves its first 6 ticks empty for that.
  - None: 012's 621C (10023, the end of a missed attack).
  - NT's dragon moves in his attacks only (34 clips, 14 of them different; no idle). Not used: 631A, 721A, 731B, 751A.
  - EX Mode: his EX body has the dragon's bones too (`Summon.add`), so the flying dragon is there beside the one wound round him (`coil`, fixed to his body: no bone to hide it with).
  - EX Burst (012's 803A, 804A: scripts 8500-8503, 8700): NT's 731A goes round him while he casts. There he is metres up, so the dragon goes with his hips frame by frame.
    To film it: `exburst player` (`cpu` is the foe's) with `PSPRECOMP_TEST_FREEZE_CPU=0`: with a frozen foe the burst waits for ever.
  `PSPRECOMP_NT_SUMMONS=0` turns it off.
- **Yuna**: 012 brings an aeon out in every attack, each a model of its own (`w_ten111` Valefor, 112, 113, 114, `w_ten115` Bahamut; docs/spawned-objects.md) that
  stands in a portal up to the hips. NT's Valefor takes the place of 012's on its 7 bones, so motions, places and hits stay. NT has no fight model of the others in
  Yuna's files; its own summons (`character/b_bah`, `b_ifr`, `b_siv` ..) are not looked at yet.

## Effect pictures (`ntmod/sparks.py`)

`sparks.write(nt, disc, recipe, folder)` (called from `nt_mod.extras`) writes 012's effect pictures in NT's shapes as `install/textures/<texture id>.png`
(docs/texture-packs.md) and the ids it wrote into `install/nt_effects.txt` (one per line, `#` = comment; the setting `nt_effects` reads it). No game code.
`python3 -m ntmod.sparks NT_FOLDER DISC OUT_FOLDER` writes all of them as one texture pack. Check: `tools/test_nt_sparks.py`.

- 012's effect pictures are `TEX` blocks inside its FEP files, not GIMs, so `texpack_extract.py` never listed them. There are 396 on the disc, nearly all 128x64
  or 128x128. 16 are shared (`general_archive/main/main.bin`) and show in every fighter's hits, sparks and smoke; a fighter's own are in `obj/p_<code>*.objx`; about
  116 belong to stages, cutscenes, assists and menus and stay as they are.
- NT's are in `effect/e_<code>.gepk` (one G1T each; `e_cmn000` 431 pictures, `e_for200` 187; a red cross or a small number is an empty place). Its particle programs are not read here; its shapes: "Effect shapes" below.
- Every mod gets the same shared pictures (the same bytes, so it does not matter whose copy loads) and its fighter's own: 14 shared, 0 to 12 own, 4-9 MB. A picture that is already in
  `install/textures` (a portrait) is never overwritten and not listed. A second build first removes what the earlier list names.
- `PICTURES` says which cell of which NT picture goes into which cell of 012's. The shape is NT's, laid where 012's was and as large; brightness is spread as in
  012's cell and the colour at each brightness is 012's (`dress`), so blending and tints in the game still fit. Bolts keep NT's own brightness (spread like 012's, a
  bolt of another thickness goes grey inside). Flipbooks take NT's frames spread over 012's. `'tile'` wraps the whole picture, `'detail'` keeps 012's picture and takes
  only NT's fine structure, `'same'` is for pictures both games made from one source (Exdeath's rings and script, the Emperor's crescents): 012's, with what is finer than
  its texels from NT's. `SOFT`: NT's veil of threads is speckle at the size it is
  drawn (no mip levels), so it is a little softer. What has no like in NT but is a plain gradient (`SMOOTH`) is drawn 8 times as large and smooth.
- Sorted 30 Dec: the fighters' other pictures are glows, rays and gradients (nothing to gain) or things NT draws differently. Tried and dropped after looking: bolts of
  single fighters (NT's are thinner or like a cartoon), rock and ice (noisy).
- A mod folder's picture wins over the applied texture pack. recomp-hd has two of the shared ones (`9ed45c1d78b74ca5`, `d143c46ee9995a18`), closer to 012 than ours, so
  they are not in `PICTURES`.
- Not done: pictures for phones (ASTC), memory on small devices (a 1024x1024 picture is 4 MB; `X` = 4 would be a quarter).

## Effect shapes (`ntmod/shapes.py`, `ntmod/gepk.py`)

`shapes.write(nt, disc, recipe, folder)` (called from `nt_mod.extras` through `move_effects.write`) puts NT's shapes into the solid things of 012's effects and writes the fighter's moveset file as
`<mod>/shapes/obj/p_<code>.objx`. `ROWS` is the hand-picked table: fighter, 012's effects, NT's file, mesh and picture, why. Check: `tools/test_nt_shapes.py`
(with `NT_FOLDER DISC`: every row on the real files).

- **Only drawn.** Of the objx nothing but the FEP (shapes and pictures) in `effe` differs. Moves, scripts and tables (types 7, 8, 5, `plya`), the places (FEPA) and sounds (FXSE) of the
  effects and their names and lengths are the disc's, byte for byte: `only_drawn` checks it at every build and refuses the file otherwise.
- **Online and replays.** Nobody compares or hashes the objx: the list of mods (name and size) is only logged, the check for a desync hashes fighters, scripts and dice.
  Tried: `mp_diverge.py --mode team2 --net lan`, one side with the shapes and one without: 2700 frames, 0 differences. A replay holds the inputs, so it plays the same
  on either side (from the code, not tried).
- **Who wins.** The program adds `<mod>/shapes` as the very last root while *NT Effect Pictures* is on (`hooks_io.cpp`), so any other mod's objx of that fighter goes first and only his
  NT shapes are lost. Our other parts write no objx: they only read the disc's, and NT's camera rig (`scene_file_read`) goes into whichever is served.
- **Fit.** NT's mesh gets the box of 012's shape, and with `outline` also its lean and taper at 16 heights (spikes of rock, Hurricane). Colours go by height from 012's corners, a
  little light from above is painted in; the picture is NT's through `sparks.dress`. With `own` (the rock of Ultimate Jecht Shot) NT's proportions and the picture's own colours stay, at the volume of 012's. `tipped` is for a shape file that 012 draws a quarter over (the rock as it falls): it is tipped back in the file, so that it shows the same side as in his hands. A shape that another effect uses too is copied first.
- **In the table** (each filmed beside 012's): Genesis Rock (Golbez), Tornado (Terra), Hurricane (Exdeath), Earthquake (Garland), Quake (Onion Knight), Cataclysm (Vaan), uncharged
  Black Materia (Sephiroth), Knight's Arrow (Ultimecia), the rock of Ultimate Jecht Shot (Jecht; the rocks of his EX Burst stay 012's).
- **Left out after filming:** Garland's Cyclone (012's has torn edges, NT's a smooth rim); Onion Knight's Blizzard and Comet and the fully charged Black Materia (too small, or behind their own
  glow: no difference to see); Ultimecia's Knight's Blade (NT's is thinner than 012's) and Lance (its blue head turned pale yellow). **Not filmable by a script, so left out:** the Emperor's tornado and Onion Knight's meteor in their EX Bursts, Ultimecia's arrows in a chase.
  **Left out on pictures of the shapes:** Twin Meteor, Black Fang, Starfall, Meteorain, half-charged Black Materia (many small rocks), all other ice, the rocks of Jecht's EX Burst, planets and balls:
  another thing in NT, or no better.

## NT's effects in 012's moves

`ntmod/move_effects.py` puts what NT draws for a move into the same move's effect of 012 (`MOVES`: fighter, 012's effect, the drawing, the numbers of 012's pieces that stay).
`python3 -m ntmod.move_effects NT_FOLDER DISC MOD_FOLDER [code ..]` writes `<mod>/shapes/obj/p_<code>.objx`; `nt_mod.extras` calls it for every built fighter (one without a move here gets `shapes.write`'s file). It is on with the setting *NT Effect Pictures*. Only the drawing changes: names, lengths
and ends of the effects stay (`only_drawn`). Effects can be added where 012 has none (`ADDED`: name, drawing, the 012 effect whose start record is copied, bone, delay, another motion that starts it), such as the flash at the start of an HP attack. Kefka's are: `NT_WINGS_SIX200`, Havoc Wing's wings
on his chest bone from tick 8 of the motion, and `NT_HEART_SIX200`, the heart of fire in his hands after Hyperdrive's shot; `only_added` checks that nothing else came or changed. A piece of an effect that plays until it is stopped
must end as it began, since its loop goes on from its last values (`steady` in the test). 012's own wings in that move are parts of Kefka's body (`wep0`, `wep1`: bones 62 and 63, shown
by script 10090 alone, ticks 46-96); `HIDDEN` names them and `write` puts them as `PART` rows into `<mod>/shapes/obj/p_six200.shots`. The program reads that file only beside the moveset file it serves
(`g_effect_parts`, hooks_io.cpp), so the wings are hidden, while drawing (`nt_parts`, camera.cpp), exactly when NT's are there: not with the switch off or another mod's moveset, and also on 012's own model. Not for an assist: `nt_actor` has none.
012's writing in Apocalypse stays (the pieces with texture 7). The debug camera does not show the wings during the stab, the game's own camera does. Check: `tools/test_nt_move_effects.py NT_FOLDER DISC`. Which moves match:
`docs/superpowers/plans/2026-12-31-nt-move-effects.md`. `afterimages` draws the copies NT leaves along a dash (Crushing Blow): 012's own first outfit, with its pictures made pale, in the poses of the motion, each one left where the fighter was; the copies look the same whatever outfit is worn.

- **Effect pictures are drawn from the effect's own memory** (`fx_bind_hook`, `runtime/hooks_models.cpp`). The game copies each picture into a 300 KB cache in video memory (`0x0412B0C0`-`0x04178000`,
  allocator `FUN_08974084`) and, when it is full, reuses the place of the one loaded longest ago, even if this frame has drawn from it. Flipbook sprites and particles are bound early and drawn from a later
  list, so a frame with more pictures than fit (NT's are up to 64 KB each, 012's 9-17 KB) showed them with another effect's picture: torn squares for a few frames, first seen at Soul Eater's last hit. The hook
  passes "no cache" to both bind functions, which they know themselves. `PSPRECOMP_FX_VRAM_CACHE=1` brings the cache back to compare. A program without this hook shows the fault.
- `taken(book, effect, wide, scale)` takes all pieces of one NT effect; the motion is made by hand, NT's is not read. `only` / `skip` choose pieces: look at the pictures first, those
  in pink and blue (noise, normal maps) only bend the air and must not be drawn. `Book.bent` finds only the plain ones of them.
- Light alone turns white over a pale floor. What must show its colour needs a solid body (`ALPHA`) below, as in `flare`.
- `Book.mesh(.., heat=)` shows NT's picture in one hue, from dim to bright (`swirl`, the Emperor's Flare). A number below 1 keeps NT's colours and lifts the dark parts (Hell's Gate's rock).
- Take NT's own meshes and pictures before drawing any by hand. A mesh's own size differs from one to the next (`pulsar_00_bullet`: 97 is .16 m, 98 is 1 m, both shown 1 m wide): measure its points, not NT's `size`.
- NT keeps several pictures side by side in one and shows one at a time: `cell=(which, of how many)`. All of it on one mesh puts a ray beside the middle it should come from.
- Rays, needles, flares, streaks, smoke, lightning, rings and splinters of our own pieces are NT's pictures (`nt_mask`, `NT_MASKS`). A card made from one has a limit for its light, and the white middle of a star is dimmed: otherwise it hides the fighters. `orb`, `dome`, `core`, `haze` and the rest of `mask()` are drawn.
- A mesh of crossed cards that looks at the camera: `facing=.25` leaves out the cards seen from their edge, which are only dotted lines.
- `near` is how much nearer to the camera a piece counts than it is. For what a fighter holds: a few centimetres, to order its own pieces, or it is drawn over the fighter.
- A ring of writing with too many triangles becomes two long pictures on a flat ring (`script`, Hell's Judgment). An effect 012 shows at several sizes has its meshes in the package once, in metres; its pieces are scaled.
- All of a fighter's effects together stay below 5 MB (`test_nt_move_effects.py`); pictures weigh most, so soft lights are 128 wide.
- A tail that bends with the way something flew is a piece of 012's own with channels 105 and 106 (effects.md): `BANDS` names it, and `Maker.effect(.., bands=)` puts copies of it with another
  picture, width and length in. It has no length while the thing stands still. A mesh behind the thing (`tail`) stays straight and is always there.
- A mesh can have points that no triangle uses: measure only the used ones.
- 012 stops some effects before their length is over (Shield of Light at about .93).

- `dust(book, effect, metre, scale)` takes the sprites of one NT effect: flash, flames, sparks, streaks. How many fly and where to is made by hand. A film is packed as 16 of its cells
  in one 256 x 256 picture and played with `Piece.cells` (012's running picture, set anew for each cell). Their order in it (`FILM`) has no three equal steps in a row: the frame smoothing takes
  those for a scroll and shows half of one cell and half of the next, cut off straight.
- In a piece that loops (`Piece.hold`) the game goes on from where a value is and does not go back to its first key: a way that does not end where it began drifts off, further each turn.
  `dust` brings all values back in the window's last six ticks, while the piece is unseen. (In one tick the step is so large that the pieces are thrown about when the game stops the effect just then.)
- 012 draws picture x vertex colour x 2: a vertex colour of 8/15 (the default of `Maker.card`) shows the picture as it is, 1.0 twice as bright.
- `shapes.tex` keeps "nothing" at nothing when it goes down to 256 colours; a mean with its neighbours shows the card's square.
- `one` / `swarm` / `shine` draw solid layers (`mask`: orb, ring, puff, haze, rays, needles) in one colour each. Light that only adds turns white over a pale floor, so NT's dark smoke
  and deep colours need them. These rules come with them:
  - The colour goes into the piece (`c`), not into the corners: a corner's colour has 16 steps, too few for a dark one.
  - Each card has a corner count of its own (`Maker.card(more=)`, triangles without area). The runtime's frame smoothing knows cards that face the camera by the place of their picture and
    their corner count; with equal ones they swap sizes for a tick.
  - Effects that start where another with the same pictures in other sizes still plays (ball in flight, blast, burst on the body) need counts apart from its: `APART`. Else the ball flickers.
  - Their pictures are written with `tex(mask=True)`, which keeps all 256 steps of the alpha; otherwise a wide glow shows rings.
  - A big flat shape is one polygon (`outline`: the hull of NT's mesh). Drawn as a whole mesh, its equal strips swap places for a tick and it tears.
  - `near=0` leaves a card at its true depth, so the body stands before it; a larger `near` pulls it toward the camera and keeps the floor from cutting it.
    Never more than 1 m (`NEAREST` in `effect_maker.py`; 94 % of 012's own pieces keep to that): with more, fire behind a fighter is drawn over them like a HUD.

## NT's effect packages: `.gepk`

`ntmod/gepk.py` reads the meshes of NT's effect packages and which effect draws which mesh with which picture
(`python3 -m ntmod.gepk NT_FOLDER effect/e_for200.gepk blackfang`). Damaged or cut files give a `ValueError`. Check: `tools/test_nt_gepk.py`
(made-up bytes). Found from the files alone; read without an error: all 297 packages of the PC version that were on the disk (30310 draws, every mesh number exists).
Little-endian; the four-letter names stand backwards in the file.

**Package** (`GEPK`): `4s 'GEPK', u32 0, version 0x01010000, header size 48, file size, parts, parts, 0, offset of the offsets, offset of the sizes, offset of
the names`. Parts start at multiples of 16: 0 = meshes (`ME1G`, G1EM), 1 = pictures (`GT1G`, an ordinary G1T: `ntmod/g1t.py`; format 0x01 = 4 bytes a texel, blue first), 2.. = one effect each (`XF1G`, G1FX),
in the order of the names. Names: package name (length byte + text), then `1DIN`: u32 size, n, ?, n x (u32, u32) search tree (not read), n x (u16 where the
end is, u16 where the start is; counted from this table), texts with a length byte. Name = start + end.

**Meshes** (G1EM): `4s, 4s version, u32 17, u16 buffers, u16 meshes`. Nothing is padded. Each buffer: u32 fields, fields x 4 u16 (1, offset, how stored: 10 = 2 half
floats, 11 = 4 half floats, 13 = 4 bytes; what for: 0 position, 3 normal, 5 uv, 6 tangent, 10 colour), u32 vertices, stride, indices, index width (1 = u16, 2 =
u32), vertices, indices (triangle strips). Then per mesh 6 x u32: buffer, 4 (= strip), first vertex, vertices, first index, indices; 18 scene packages (version 0) have
the last four as u16. Then 20 bytes per mesh that look like a checksum (not read). Many meshes end in 8 tiny triangles with alpha 0 in the corners of a large box
(their bounds, for culling): leave out what has alpha 0 before measuring or drawing a mesh.

**Effects** (G1FX): only the nodes that draw a mesh are read; they are found by their head, the tree around them is not walked. A number that points somewhere counts
from the place it stands at. Node: i32 size, kind (7 = mesh, others flat cards), 354 or 352, 1, 1, +20 offset of the look. +0x240: u16 1, u16 n, +0x248 offset of n
mesh numbers (with n > 1 one of them is taken by weight). Look: +4 0x70006 for a mesh, +0x28 u16 blend, draw flags, picture (number in the G1T), wrap; +0x30 colour,
blue first (B, G, R, A; `Draw.colour` is as in the file): Golbez's 255, 32, 128 is his violet; +0x34 size x, y, z.

| | |
|---|---|
| Known (checked on pictures of the meshes) | names, meshes, colours, uv, which mesh has which picture, size and colour of a node |
| Guessed | blend 0 = over, 1 = add (2 to 6 occur: 5 on solid crystal and rock); size in cm; the weights |
| Card, streak (`sprites`) | flames, sparks, flashes: a look of the kind 0x70000 (a card that looks at the camera) or 0x70002 (a streak along its flight), found by that number at look + 4. Blend, picture, colour and size (cm) stand as in a mesh's look. The first word of a card's look: way to its film, `i32 kind, i32 ?, f32 cells a second, u32 n`, then n x 4 floats (left, top, right, bottom of the picture) |
| Shapes made of points | Kefka's heart (`hyperdrive_01_shoot`) is no mesh or picture: four curves filled with points, a ribbon through them, and eddies that stir them. A curve is a 4 x 4 matrix of 16 floats (rows x, y, z, place, in cm), then radius, 0, angle (radians); its points are place + radius * (cos t * x + sin t * z), t from 90 degrees - angle to 90 degrees. `move_effects.heart_line` |
| Not read | life time, start times, motion, uv scrolling, how many are thrown out, the trails. Also the shaders: some pictures are bump maps (Tornado's 227), lit or bent by NT's own shader |

**Putting a shape into 012** (`shapes.pack`): only the FEP in `effe` differs (`dfx/fep.py`: `clone_resource`, `relink`, `set_res_bytes`). What works:

- `MDL` with one prim of triangle strips joined into one, vertex type 0x11E (u16 uv, 8888 colour, s16 position, 16 bytes a vertex): sharper than 012's bytes and drawn as it
  is; 13488 vertices in one prim are fine. Keep 012's material word, cull bit and group flag, and turn the triangles over if they face the other way than 012's.
- `TEX` 256x256 with 256 colours, new id; the picture is NT's through `sparks.dress`, so colours, brightness and see-through stay 012's.
- Fit NT's mesh to the box of 012's; effects are lit by ambient light only, so put a little shading into the vertex colours. Several effects can share a shape
  (Genesis Rock's rocks are also the meteors of the EX burst): copy it and relink the one effect.
- 012's uv scrolling counts in texels and repeats often: Tornado needed NT's uv 6 times as dense to turn as fast as 012's.
- NT's tornado is bent by a shader that 012 has not; its soft layer (picture 228) is grain here, so only Terra's (approved as it is) has it.
- To film an effect use the game's own camera and a real press: a move started with `action` has its effects in the wrong place, and the debug camera does not
  show effects where they are. In a `batch` file `+<ms>` counts from the last `waitidle` or `sync`: send press and release as two batches.

## Outfits that are not on the disc

A DLC costume (`_4P`) or an added skin (costume 5 and up) has no NT motions in its model. `outfit_make` (`runtime/hooks_io.cpp`) opens the model (DLC files are decrypted), puts
the NT motions of the fighter's first outfit in, and writes it to `<mods>/.nt_outfits/`; the game then loads that file. Online the motions are the ones the match agreed on, also
when they came from another player. Log: `[NTSCENES] obj/p_x_4p.gmo (not on the disc): NT scenes put in`, or `012's scenes: <why>`. Off: `PSPRECOMP_NT_OUTFITS_OLD=1`. Check: `mp_nt_dlc_outfit`.
