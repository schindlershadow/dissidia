# Stage light sources

Which pieces of the stages are light sources: lamps, crystals, lava, lasers, glowing panels. Found for HDR (December 2026), written down so ray-traced
lighting can use the same list, then completed from the stage models on the disc. Paths here are relative to `psprecomp/`.

A piece is named by its **texture hash + vertex format**, the pair both systems already use in `stage_lights.txt`:

| Line | Used by | Effect |
|---|---|---|
| `shine <hash> <vt> <0..4>` | HDR highlights (`psp_stage_shine`) | the piece itself is brighter than paper white, that many times its own light. Lights nothing around it |
| `glow <hash> <vt> <r> <g> <b> <radius> <intensity>` | ray-traced lighting (`psp_stage_glow_find`, `glow_draw`) | a point light at the centre of every object, with ray-traced shadows |
| `light <x> <y> <z> <r> <g> <b> <radius> <intensity> [clear]` | ray-traced lighting (`stage_lights`) | a point light at a fixed place, no matter what is drawn |

The hash is the same in every run (content, palette and size: `ge_texture_bound_hash()`). Built-in tables: `builtin_shines`, `builtin_glows`,
`builtin_lights` in `runtime/src/psp_screenfx.cpp`. `glow` lines in the file replace the built-in glows of that stage; the same for the other two kinds.

## The sources

Vertex format `011a` = `0000011a` (static stage geometry), `0099` = `00000099`, `0299` = `00000299`. **Colour** = average of the brightest fifth of the texture, brightest
channel scaled to 1: a starting value only. It leaves out the vertex colour, so a white or grey texture can look coloured in the game (Crystal World's
crystals are white in the texture and orange on screen; the light editor's T key reads the real colour). **HDR** = the `shine` strength, `-` = not used for HDR: it already glows, there was no visible gain, or (the ice on 21) it is no light source and glowed in hard-edged patches.
The HDR strengths are the ones in `builtin_shines`.

| Stage | Piece | Hash | Format | Colour | HDR | Ray-traced lights |
|---|---|---|---|---|---|---|
| 1 Pandaemonium | pink gems | 557331bc | 011a | 1.00 0.67 0.95 | - | 8 placed lights, pink ones among them |
| 3 World of Darkness | pink laser lines (blended) | 712e5974 | 011a | 1.00 0.60 0.96 | - | 4 placed lights on the two long lines, 5 on the floor openings and cyan plates |
| 4 Lunar Subterrane | the Earth in the sky | 8fe50621 | 011a | 0.95 1.00 0.95 | 1 | none |
| 9 Crystal World | tall crystals, the body | 1bca4469 | 011a | 1.00 0.93 0.84 | 1 | **glow** 1.00 0.62 0.42, radius 12, intensity 1.3 |
| 9 | the top and bottom faces of those same crystals | 61edd277 | 011a | 1.00 1.00 1.00 | 1 | none: the body has the light, both would light each crystal twice |
| 9 | flat crystals, the sides | ae1d6a3a | 011a | - | - | **glow** 1.00 0.62 0.42, radius 11, intensity 1.0 |
| 9 | the big crystal in the sky, and shards | 72707798 | 0099 | 1.00 0.96 0.96 | 1 | 1 placed light |
| 10 Dream's End | lava / fire sea (blended) | 6ac1cb75 | 011a | 1.00 0.89 0.49 | - | 5 placed lights above the lava, 4 on the light strips of the walkway |
| 10 | flames (blended) | 7bcbe24c | 011a | 1.00 0.89 0.62 | - | none |
| 15 Empyreal Paradox | the floor and the sky (no crystals) | 8466d0a3 | 011a | 1.00 1.00 1.00 | - | none: a mark puts a light inside the floor |
| 15 | centre crystal and drifting sky shards (0299), shards (0099) | e22c8d4c | 0099, 0299 | 1.00 1.00 1.00 | - | no mark: in the game this texture is one big piece in the centre and shards that drift in the sky, never a crystal of its own at the four places below; 1 placed light in the centre |
| 16 Sky Fortress Bahamut | red floor panels | fbb00424 | 011a | 1.00 0.50 0.45 | 2 | 4 placed lights for all the red panels |
| 16 | | f255fe1d | 011a | 1.00 0.56 0.52 | 2 | none |
| 16 | | 2547788b | 011a | 1.00 0.50 0.45 | 2 | none |
| 16 | | 793b0b1a | 011a | 1.00 0.49 0.44 | 2 | none |
| 16 | | 5086b1e6 | 011a | 1.00 0.47 0.42 | 2 | none |
| 16 | | 2968c471 | 011a | 1.00 0.40 0.35 | 2 | none |
| 16 | | b866d92b | 011a | 1.00 0.50 0.45 | 2 | none |
| 16 | orange energy lines | 2b44749b | 011a, 0099 | 1.00 0.44 0.16 | 2 | 6 placed lights along the rails |
| 16 | cyan light strips | 60baef74 | 0099 | 0.21 1.00 1.00 | 2 | none: 138 to 164 m away |
| 16 | small orange wall lamps | 7469c119 | 011a | 1.00 0.67 0.48 | 2 | 4 placed lights |
| 17 Orphan's Cradle | lightning / light streaks (blended) | cd8e6986 | 011a, 0099 | 1.00 1.00 1.00 | - | none |
| 18 Phantom Train | ceiling lamps | 77b09fc7 | 011a | 1.00 0.87 0.68 | 2 | 11 placed lights in a row at y 7.6 to 7.9, apparently these lamps |
| 21 Pandaemonium, Top Floor | ice blocks and spikes | c86e487f | 011a | 0.81 0.86 1.00 | - | **glow** 0.55 0.72 1.00, radius 12, intensity 1.2 |
| 21 | ice clusters | 35b8281c | 011a | 0.78 0.83 1.00 | - | **glow** 0.55 0.72 1.00, radius 18, intensity 1.5 |
| 21 | yellow galaxy in the sky (never in view from the start position: its HDR glow is not confirmed by a picture) | edec06b1 | 011a | 1.00 0.96 0.80 | 2 | none |
| 21 | white galaxy in the sky | ce7bfde2 | 011a | 1.00 0.94 0.88 | 2 | none |
| 21 | blue spiral galaxy in the sky | 7f4c5635 | 011a | 0.87 0.94 1.00 | 2 | none |
| 21 | pale spiral galaxy in the sky | 33547faa | 011a | 0.86 0.96 1.00 | 2 | none |
| 21 | small cyan and red nebula in the sky | 8cd63785 | 011a | 0.95 0.97 1.00 | 2 | none |
| 21 | red nebula with a white core in the sky | 5e99cf00 | 011a | 1.00 0.83 0.91 | 2 | none |

## Where they stand, and what the start position does not show

Read from the stage models. Positions are x, y, z of the centre in stage metres (the numbers a `light` line takes), sizes are width x height x depth. A piece that is only here
was missing from the table above; its colour was not measured on screen. "Backdrop" means too far away for a point light.

| Stage | Piece | Hash | Where |
|---|---|---|---|
| 0 Old Chaos Shrine | pink sky | 35868b70 | backdrop |
| 1 Pandaemonium, 2 (`two05`, same pieces) | red plasma under the floors | 9cfb633e | (-8, 0, -8) 24x16, (-5, 0, 5) 18x6, (-8, -2, -31.5) 24x15, (8, 2, -36) 8x8, (-32, 0, -40) 8x16, (-4, 4, -47) 16x22 |
| 1, 2 | swirling doors | 10a63897 | (4, 4, 2) 8 high, (-4, 10, -58) 12 high |
| 1 | pink gems | 557331bc | 89 parts along the walls, e.g. (4, 3, -13.9), (-20, 7, -10.2), (4, 9, -26.3), (-1, 17.2, -48) |
| 3 World of Darkness | pink laser lines | 712e5974 | two long ones at (+-5.7, 1.8, 9), 38 long in z; arcs across the stage at (0, 3.3, 11), (0, 4, 3), (0, 4.8, -5), 26 to 34 wide; two diagonals round (+-5.8, 11.2, 1.5), 44x21x54 |
| 3 | glowing floor openings | 06074f8c, e42f419c (the shine above them) | upper floors, 20x16: (-1, 22, -14.7), (16, 24, 9.3), (-16, 20, 6.3); lower ones, 8x16: (-1.5, 0, 6.1), (-1.5, 0, -2.1), (-20.2, -2, -16), (17, -2, -16), (3.5, -2, 24), (-8, -2, 24); (0, -12, -28) 8x8 |
| 3 | cyan plates, 8x8 | 03522a2a | (4.8, 22, -11), (-6.8, 22, -11), (21.8, 24, 13), (10.2, 24, 13), (-10.2, 20, 10), (-21.8, 20, 10) |
| 3 | green storm | ff57d1dc | (0, -13, -16) and (0, -43, -16), 36 wide |
| 6 Kefka's Tower | glowing capsules | eea03d91 | y 35.2, x / z: -27 / -6, -14 / 27, -6 / -27, -4 / -4, 4 / 11, 22 / -19, 27 / 6. The placed lights are these |
| 7 Planet's Core | lifestream rails | e0227eae | 11 curved rails, each about 20 to 37 across, round the whole stage. No light: the 5 placed ones cover the stage |
| 7 | green sky | 432edb31, 5a0086f8 | backdrop |
| 8 Ultimecia's Castle | moon, blue fog | 0f66a709, 4f825658 | backdrop |
| 9 Crystal World | tall crystals (bodies) | 1bca4469 | 33, 12 high, e.g. (-6.1, -0.1, 15.8), (-4.4, -3.1, 14.1), (4, -3.1, 9.3), (5.5, -0.1, 7.3), (7.5, 2.9, 5.6) |
| 9 | flat crystals | ae1d6a3a (sides), 5d580631 (top and bottom) | 32, 8x4x7, e.g. (-16.2, -5, -13.3), (-20, -1, -2.5), (-14, -1, 7.9), (22, 0, 0), (22, 0, -13.9) |
| 9 | glowing floors | 9cf2942c, 35348ed7 | (0, -0.3, 0) 16 wide; (0, -1.1, 19.8) 12 wide. No light: the floor is bright already |
| 9 | sky crystal | 72707798 | (0, 12, -55) |
| 10 Dream's End | light strips in the floor | 13b607be | ring round (0, 0, 1.1), 24x22; walkway (+-3.8, 0, -23), 25 long; (+-2.2, 0, -37.3) |
| 10 | lava | 6ac1cb75 | y -44 and -40, about 190 wide round (0, 16) |
| 10 | flames | 7bcbe24c | (-12, 40, 126): backdrop |
| 11 Edge of Madness | lava | cea35290 | the floor, y 0 to 0.5: (0, -5.6), (+-10, -4.4), (+-6, 5.8) in x, z |
| 11 | sword lines | b4eeec46 | 82, most of them hundreds of metres away: backdrop. The stage cannot be picked normally, so it has no lights |
| 15 Empyreal Paradox | breakable crystals (from the files; not seen as draws of their own in the game) | e22c8d4c (0299) | (0, 4, +-22), (+-22, 4, 0) |
| 15 | halo round each of them, and in the sky | e98c3cf6 | (0, 4.1, +-22), (+-22, 4.1, 0) 5.6 wide. No light: it stays when the crystal breaks |
| 16 Sky Fortress Bahamut | red floor panels | the seven of the table | y 0, a 16x16 square round (0, 0) |
| 16 | orange rails | 2b44749b | from (+-12.3, 0.1, 46) straight to z 4, then out to (+-27, -21.5), (+-30, -36) and back in to (+-24, -64); (+-3.4, -3.9, -40.1), 25 long |
| 16 | wall lamps | 7469c119 | x +-15, y 1 to 4.4, z 16, 24, 32, 40, 48 |
| 16 | red wall at the hangar end | 31a7733b, 69ebedf4 | (0, 2, 52.5), 21 wide |
| 16 | cyan ring | 60baef74 | (+-17, -15, 139), (+-17, -17, 164): backdrop |
| 17 Orphan's Cradle | rings | cd8e6986 | z beyond +-200: backdrop |
| 17 | near light streaks | cd8e6986 | (+-20.6, 4.1, -60.7), (+-40.6, -1.9, 16.8), (+-5, -1.7, 44), (0, 2.1, -44), (0, 2.1, -80). No light: the stage is bright already |
| 18 Phantom Train | lamp strip | 77b09fc7 | (20, 8, 0), 42 long in z. The placed lights are these lamps |
| 21 Pandaemonium, Top Floor | ice cones | c86e487f | 12, y 2.6: (+-8, -10), (+-8, 2), (+-8, 14), (+-20, 6), (+-20, -18), (+-24, -6) in x, z |
| 21 | ice clusters | 35b8281c | about 20, y 1.3, e.g. (-7.7, -18.1), (13.9, 6.6), (-5.7, -4.3), (12.3, -15.4) in x, z |
| 21 | glowing floor lines | df05acfa | the whole floor, 63x46. No light: the ice has them |

4 Lunar Subterrane has only the Earth and, opposite, the sun (backdrop: a white fan of vertex colours, no picture of its own; [nt-stages.md](nt-stages.md)). 5 The Rift, 12 Order's Sanctuary, 19 M.S. Prima Vista and 20 Crystal Tower have bright skies and no source (19 has one soft light overhead, for the fighters' shadows). 13 and 14 do not exist. Omega
entries load the same maps. **Not covered:** what a fight adds, such as effects, and the second form of a stage if it is not in `map/<name>.gmo`.

The breakable objects are separate models (`f_*.gmo` in `map/maparc_<name>_*.mpk`) that borrow the stage's textures by name. The ones with a source from this list: 9 (tall and flat
crystals, the sky crystal's shards), 15 (crystals and halo), 16 (a rail, a cyan ring), 17 (streaks), 21 (ice cones). Some names are not in the stage file (0, 1, 2, 6, 15, 16, 17, 18, 21)
and were not followed up.

To read them again, from `../spectator/web`:

`DISC=<extracted disc> OUT=<folder> node tools/stage_textures.mjs [stage ids]`

It writes a JSON file per stage with every texture under the game's own hash (worked out from the file, checked against the 26 hashes above that were read in the game), its mesh parts
with position and size, and the picture as raw RGBA.

## Before turning them into ray-traced lights

- **Limits.** 12 `glow` lights per scene, the nearest to the player, and 24 lights in all: EX cores, then placed lights, glowing pieces, effects (attacks). Whatever comes
  last is dropped, so a stage with 24 fixed lights has no light from attacks. The built-in lists
  stay at 16 fixed lights or fewer.
- **Large pieces.** `glow_draw` puts one light at the centre of the bounding box of each object (parts with a common corner, and objects stuck in each other, count as one). That fits a lamp or a crystal. It does not fit a floor (16), a lava sea (10)
  or a long laser (3): one light in the middle, or inside the ground. They need several lights along the surface, or placed `light` lines.
- **Only pieces that write depth are seen** by `glow_draw`. It also skips pieces whose texture is mostly transparent. The blended ones
  above (712e5974, 6ac1cb75, 7bcbe24c, cd8e6986, e22c8d4c on 0099) therefore need placed lights.
- **Sky pieces** (Earth, galaxies) are backdrops. A point light there falls off long before it reaches the floor; if anything they set the direction and colour of the stage's main light.
- **No double lighting.** Phantom Train's lamps, Kefka's Tower's capsules and Pandaemonium's gems already have placed lights. Replace those or leave the piece out. Two pieces of one
  object (body and top of a crystal) are two objects for `glow_draw`: mark one.
- **Bright surfaces.** Stage lights only get the room left up to white, so a light on an already bright floor or fighter adds little.
- **Cost.** A piece's parts are worked out once; a moving one is a new piece in every frame, so do not mark things that move. A marked skinned draw is not captured on the worker threads. More lights also mean more shadow rays.
- **When it shows.** Lights need Ray-Traced Shadows and Contact Shadows on. Without ray tracing none of this has an effect, unlike `shine`, which only needs an HDR display.

## Finding and checking pieces

`games/dissidia/tools/stage_lights_ab.py` makes before / after pictures of ray-traced stage lights. For HDR: `games/dissidia/tools/stage_shine.py --work W --out O --stages 16` makes a sheet per stage: views, and every bright texture with its hash and format.
`PSPRECOMP_SHINE_LOG=1` logs each stage piece drawn, `PSPRECOMP_TEX_DUMP=hash` dumps the textures under their hash. In game: Settings > Debug > Light Editor, G marks the piece nearest
the selected light as `glow`. Background: [VULKAN_PORT.md](../../../docs/VULKAN_PORT.md), "Stage looks and stage lights" and "Glowing stage pieces".
