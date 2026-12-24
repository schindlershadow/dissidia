# Stage light sources

Which pieces of the stages are light sources: lamps, crystals, lava, lasers, glowing panels. Found for HDR (December 2026), written down so ray-traced
lighting can use the same list. Paths here are relative to `psprecomp/`.

A piece is named by its **texture hash + vertex format**, the pair both systems already use in `stage_lights.txt`:

| Line | Used by | Effect |
|---|---|---|
| `shine <hash> <vt> <0..4>` | HDR highlights (`psp_stage_shine`) | the piece itself is brighter than paper white, that many times its own light. Lights nothing around it |
| `glow <hash> <vt> <r> <g> <b> <radius> <intensity>` | ray-traced lighting (`psp_stage_glow_find`, `glow_draw`) | a point light at the centre of every connected part of the mesh, with ray-traced shadows |
| `light <x> <y> <z> <r> <g> <b> <radius> <intensity>` | ray-traced lighting (`stage_lights`) | a point light at a fixed place, no matter what is drawn |

The hash is the same in every run (content, palette and size: `ge_texture_bound_hash()`). Built-in tables: `builtin_shines`, `builtin_glows`,
`builtin_lights` in `runtime/src/psp_screenfx.cpp`. `glow` lines in the file replace the built-in glows of that stage; the same for the other two kinds.

## The sources

Vertex format `011a` = `0000011a` (static stage geometry), `0099` = `00000099`, `0299` = `00000299`. **Colour** = average of the brightest fifth of the texture, brightest
channel scaled to 1: a starting value only. It leaves out the vertex colour, so a white or grey texture can look coloured in the game (Crystal World's
crystals are white in the texture and orange on screen; the light editor's T key reads the real colour). **HDR** = the `shine` strength, `-` = not used for HDR: it already glows, there was no visible gain, or (the ice on 21) it is no light source and glowed in hard-edged patches.
The HDR strengths are the ones in `builtin_shines`.

| Stage | Piece | Hash | Format | Colour | HDR | Ray-traced lights today |
|---|---|---|---|---|---|---|
| 1 Pandaemonium | pink gems | 557331bc | 011a | 1.00 0.67 0.95 | - | 8 placed lights, pink ones among them |
| 3 World of Darkness | pink laser lines (blended) | 712e5974 | 011a | 1.00 0.60 0.96 | - | none |
| 4 Lunar Subterrane | the Earth in the sky | 8fe50621 | 011a | 0.95 1.00 0.95 | 1 | none |
| 9 Crystal World | tall crystals | 1bca4469 | 011a | 1.00 0.93 0.84 | 1 | none |
| 9 | breakable crystals | 61edd277 | 011a | 1.00 1.00 1.00 | 1 | **glow** 1.00 0.74 0.62, radius 10, intensity 1.5 |
| 9 | small crystal clusters | 72707798 | 0099 | 1.00 0.96 0.96 | 1 | none (the stage also has 1 placed light: the sky crystal) |
| 10 Dream's End | lava / fire sea (blended) | 6ac1cb75 | 011a | 1.00 0.89 0.49 | - | 2 placed lights, one low |
| 10 | flames (blended) | 7bcbe24c | 011a | 1.00 0.89 0.62 | - | none |
| 15 Empyreal Paradox | breakable crystals | 8466d0a3 | 011a | 1.00 1.00 1.00 | - | **glow** 1.00 0.90 0.80, radius 14, intensity 1.5 |
| 15 | centre crystal (blended) | e22c8d4c | 0099, 0299 | 1.00 1.00 1.00 | - | **glow** on 0299 only, same values; 1 placed light in the centre |
| 16 Sky Fortress Bahamut | red floor panels | fbb00424 | 011a | 1.00 0.50 0.45 | 2 | none |
| 16 | | f255fe1d | 011a | 1.00 0.56 0.52 | 2 | none |
| 16 | | 2547788b | 011a | 1.00 0.50 0.45 | 2 | none |
| 16 | | 793b0b1a | 011a | 1.00 0.49 0.44 | 2 | none |
| 16 | | 5086b1e6 | 011a | 1.00 0.47 0.42 | 2 | none |
| 16 | | 2968c471 | 011a | 1.00 0.40 0.35 | 2 | none |
| 16 | | b866d92b | 011a | 1.00 0.50 0.45 | 2 | none |
| 16 | orange energy lines | 2b44749b | 011a, 0099 | 1.00 0.44 0.16 | 2 | none |
| 16 | cyan light strips | 60baef74 | 0099 | 0.21 1.00 1.00 | 2 | none |
| 16 | small orange wall lamps | 7469c119 | 011a | 1.00 0.67 0.48 | 2 | none |
| 17 Orphan's Cradle | lightning / light streaks (blended) | cd8e6986 | 011a, 0099 | 1.00 1.00 1.00 | - | none |
| 18 Phantom Train | ceiling lamps | 77b09fc7 | 011a | 1.00 0.87 0.68 | 2 | 11 placed lights in a row at y 7.6 to 7.9, apparently these lamps |
| 21 Pandaemonium, Top Floor | ice blocks and spikes | c86e487f | 011a | 0.81 0.86 1.00 | - | none |
| 21 | ice clusters | 35b8281c | 011a | 0.78 0.83 1.00 | - | none |
| 21 | yellow galaxy in the sky | edec06b1 | 011a | 1.00 0.96 0.80 | 2 | none |
| 21 | white galaxy in the sky | ce7bfde2 | 011a | 1.00 0.94 0.88 | 2 | none |
| 21 | blue spiral galaxy in the sky | 7f4c5635 | 011a | 0.87 0.94 1.00 | 2 | none |
| 21 | pale spiral galaxy in the sky | 33547faa | 011a | 0.86 0.96 1.00 | 2 | none |
| 21 | small cyan and red nebula in the sky | 8cd63785 | 011a | 0.95 0.97 1.00 | 2 | none |
| 21 | red nebula with a white core in the sky | 5e99cf00 | 011a | 1.00 0.83 0.91 | 2 | none |

No light source found by the survey on 0 Old Chaos Shrine, 5 The Rift, 6 Kefka's Tower, 7 Planet's Core, 8 Ultimecia's Castle, 12 Order's Sanctuary,
19 M.S. Prima Vista and 20 Crystal Tower (6, 7 and 8 do have placed lights). The survey saw each stage from the start position only, so a source elsewhere or in a
stage's second form (Planet's Core changes form in a fight) can be missing. It also skipped textures with
less than 2 % bright pixels, so a small bright core elsewhere can be missing (that is how four of the sky pieces on 21 were missed at first; `stage_shine.py` now lists from 0.2 %,
the other stages were not surveyed again). The yellow galaxy on 21 was never in view from the start position, so its glow is not confirmed by a picture. Not surveyed: 11 Edge of Madness (`org00`, only an Omega entry loads it) and 2 (`two05`, no list entry); 13 and 14
do not exist. Omega entries load the same maps, so they are covered.

**To find the rest without playing:** the whole stage is on the disc as `map/<name>.gmo` (names per stage id: [spectator.md](spectator.md), "Stage ids and names"), with all textures and
every mesh's position. `../spectator/web/tools/gen_blockouts.mjs` already reads those files (floor levels, playfield in `tools/roi.json`) and `../spectator/web/src/iso/stagemap.js` draws them. Reading them gives every
source and where it stands, also for large surfaces that need several lights. The hash in the table is the game's own (`ge_texture_bound_hash()`), so a texture from the file has to be matched
to it by picture or hashed the same way.

## Before turning them into ray-traced lights

- **Limits.** 12 `glow` lights per scene, taken in draw order, and 24 lights in all: EX cores, then placed lights, glowing pieces, effects (attacks). Whatever comes
  last is dropped, so a stage with 24 fixed lights has no light from attacks.
- **Large pieces.** `glow_draw` puts one light at the centre of the bounding box of each connected part. That fits a lamp or a crystal. It does not fit a floor (16), a lava sea (10)
  or a long laser (3): one light in the middle, or inside the ground. They need several lights along the surface, or placed `light` lines.
- **Only pieces that write depth are seen** by `glow_draw`. Not checked for the blended ones above (712e5974, 6ac1cb75, 7bcbe24c, cd8e6986, e22c8d4c on 0099).
- **Sky pieces** (Earth, galaxies) are backdrops. A point light there falls off long before it reaches the floor; if anything they set the direction and colour of the stage's main light.
- **No double lighting.** Phantom Train's lamps, Pandaemonium's gems and Dream's End already have placed lights. Replace those or leave the piece out.
- **Cost.** The parts are worked out again for every marked draw in every frame, and a marked skinned draw is not captured on the worker threads. More lights also mean more shadow rays.
- **When it shows.** Lights need Ray-Traced Shadows and Contact Shadows on. Without ray tracing none of this has an effect, unlike `shine`, which only needs an HDR display.

## Finding and checking pieces

`games/dissidia/tools/stage_shine.py --work W --out O --stages 16` makes a sheet per stage: views, and every bright texture with its hash and format.
`PSPRECOMP_SHINE_LOG=1` logs each stage piece drawn, `PSPRECOMP_TEX_DUMP=hash` dumps the textures under their hash. In game: Settings > Debug > Light Editor, G marks the piece nearest
the selected light as `glow`. Background: [VULKAN_PORT.md](../../../docs/VULKAN_PORT.md), "Stage looks and stage lights" and "Glowing stage pieces".
