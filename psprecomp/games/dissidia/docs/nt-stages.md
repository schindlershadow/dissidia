# NT's surfaces and skies on 012's stages

Two local mods made from the user's own NT install (31 Dec): `nt-stages` (NT's rock, stone, metal, wood in 012's stage pictures) and `nt-sky` (NT's skies, six stages).
Only looks: no game code, no collision. NT's pictures stay on the user's machine: `nt_mod.py stages` makes both mods there (`ntmod/stages.py`, `ntmod/skies.py`; "In the installer" below).
Lamps and glowing pieces of the stages: [stage-light-sources.md](stage-light-sources.md). How pictures are replaced: [texture-packs.md](texture-packs.md).

## Which stage is which

Stage id, 012's file `map/<name>.gmo`, what was done:

| Id | File | Stage | Surfaces | Sky |
|---|---|---|---|---|
| 0 | one00 | Old Chaos Shrine | stone | NT's storm clouds in the hole of the roof, in 012's pink (pictures only) |
| 1 | two00 | Pandaemonium | none: NT has nothing like it | closed in |
| 3 | thr00 | World of Darkness | stone | 012's is good |
| 4 | for00 | Lunar Subterrane | rock, ground, crystals, Earth | NT's nebula, new stars, a new sun |
| 5 | fiv00 | The Rift | stone, rubble, grass, planks | 012's is good |
| 6 | six00 | Kefka's Tower | metal | the red opening has no surface a picture could go on |
| 7 | sev00 | Planet's Core | crag, cliff, dirt | 012's is good |
| 8 | eht00 | Ultimecia's Castle | stone, brick, wood, steel | tried, no gain: the swirl one sees is another surface |
| 9 | nin00 | Crystal World | none | 012's is good |
| 10 | ten00 | Dream's End | plaster, cliff | NT's nebula |
| 11 | org00 | Edge of Madness | none | not photographed: `battle_test`'s fast start has no list index for it |
| 12 | org50 | Order's Sanctuary | none | 012's is good |
| 15 | ele00 | Empyreal Paradox | none | closed in |
| 16 | twe00 | Sky Fortress Bahamut | steel | NT's bank of clouds |
| 17 | thn00 | Orphan's Cradle | marble, stone, steel | closed in |
| 18 | vsi00 | Phantom Train | wood, planks, cliff, steel | closed in |
| 19 | vni00 | M.S. Prima Vista | stone, wood, planks | the evening sky of NT's Alexandria behind 012's city |
| 20 | vth00 | Crystal Tower | stone, cliff, bark, grass, planks | closed in |
| 21 | vtw00 | Pandaemonium - Top Floor | steel, stone | NT's nebula, 012's galaxies on it |

NT's stages: S01 Cornelia, S02 Pandaemonium, S03 Floating Continent, S04 Lunar Subterrane, S05 Interdimensional Rift, S06 Narshe, S07 Midgar, S08 Promised Meadow, S09 Alexandria, S10 Besaid,
S11 Stellar Fulcrum, S12 Rabanastre, S13 Eden, S14 Porta Decumana, S15 Akademeia. Surfaces are in `stage/Sxx_00.gmpk`.

**NT's stage models do not fit.** Even the stage both games have, Lunar Subterrane, has another layout: 012 an island of about 107 x 93 m with pillars, NT a crater about 140 m wide with over
1.5 million triangles. The floor would not match 012's collision, so at most scenery (the rim round the island); on hold (user, 31 Dec).

## Surfaces (`nt-stages`)

- 012's picture keeps its layout, colour and mean light; only NT's structure goes on it: the logarithm of NT's picture minus its own blur (so no large stains), scaled, times 012's. Matched by
  material, by hand. Lamps and gilding are spared.
- **The game makes its raised surfaces from light and dark**, so what NT adds becomes pits. Two answers: on bricks only fine grain (up to 6 texels), or the joints melt; and each picture
  brings `<id>.shape.png`, from 012's own picture (bare rock: halfway to NT's), see [GRAPHICS](../../../docs/GRAPHICS.md). Needs a build from e6eb240f on; older ones ignore the file.
- Resize colour and alpha apart, or the colour under clear parts goes black.

## Skies (`nt-sky`)

**Where NT has them:** `effect/e_scmnSxx.gepk`, part 1 (a G1T, see "NT's effect packages" in [nt-models.md](nt-models.md)), not in the stage files. Picture numbers: S09 19 (evening sky,
4096x1024, the upper half of the sky all round) and 21, S03 4 and 5 and S31 4 (bands of cloud), S05 16 (nebula), S31 3 (storm clouds, 2048x2048), S00 6, S08 13, S12 17, S13 17 (clouds). All of them
repeat without a seam. NT has no picture of a sun.

**Two ways to put one in:**

1. *Pictures only*, under the ids of 012's pictures, where 012's own picture coordinates do (Old Chaos Shrine). With HD Textures off 012's sky shows.
2. *A stage file of our own*, `<mod>/install/map/<map>.gmo`, when the sky needs other picture coordinates. The file may be larger than 012's. Then:
   - The stage's own small pictures must be in it too, or HD Textures off shows 012's old pictures at the new coordinates. 256 colours, swizzled or not (`dfx.gim.encode`, `encode_indexed`, `wrap_for_gmo`).
     Noise of +-3 before the colours are picked hides steps in a dark sky. Two very different things in one picture: give each its own half of the palette (the sun's halo showed rings).
   - The small picture's id is new, so the HD picture goes under that id (`tools/texpack_id.py`). **Every other mod's picture for the old id stops working**: `nt-stages` has NT's Earth under 012's
     id, and it was gone when Earth and the sun went into one picture; `nt-sky` carries it itself now. Look for the old id in the other mods first.
   - Only the vertices are changed, in place: picture coordinates are two `u16` (value = raw / 32768 x scale + offset, the file's own), colours 4444. 012 paints its skies with vertex colours; make
     them white where the new picture has the colour already.
   - Keep coordinates half a texel or more off the picture's edge, or the opposite edge shows as a line.
- **Repeats**: 012's domes repeat a picture 4 to 8 times round. What goes unseen in a gradient shows at once in a nebula. Lunar Subterrane has one picture over 180 degrees, mixed from the nebula and the
  nebula turned, by a slow mask that itself repeats; tint by vertex colour (Top Floor) helps too.
- Near the zenith the columns of such a picture meet in a point: a seam there is a streak from below. Compare neighbouring columns (the wrap too) before photographing.

**Lunar Subterrane's sun** was no picture: a fan of 16 triangles, white in the middle, clear at the rim (`00B_earth_flare1`, on Earth's material; `00B_earth_flare` is Earth's halo). Now the picture
is Earth | sun side by side, the fan is 1.7 times as wide and white throughout. As seen from the moon (user): pure white, a hard edge, a little glare, no haze, and Earth 3.67 times as wide.

## In the installer

- Choice "NT stages and skies" (`nt_stages`, under the extra `nt_models`, on by default): `nt_mod.py stages --work W`; off: `stages --off`; an app update runs `stages --if-outdated`. About 560 MB.
- **Change something**: the tables are in `ntmod/stages.py` (`TABLE`, `MATERIALS`, `MOON`), one function per sky in `ntmod/skies.py`. Then raise that file's `VERSION`, or installs keep the old one.
- **The pictures are made on our HD pack**, from the install's own pack folder, or those 238 (57 MB) downloaded from the pack at the commit they were tuned on (`stages.PACK`), or, without a
  network, the disc's own four times as large (a `NOTE:` says so).
- A sky with its own stage file needs exactly the disc's file it was fitted to (`skies.FILES`, sha256). Another edition's stage keeps 012's sky, with a `NOTE:`.
- It never stops an install: what fails is a `NOTE:` on the last page. Each mod is made beside the old one and swapped in whole. Switched off in Settings > Mods, it stays off.
- Pictures under clear parts: resize with `stages.enlarge`, not `Image.resize` on RGBA (it blackens them, which also moves the mean light `same_light` works from).
- Tests: `tools/test_nt_stages.py` (no NT needed), `setup/tests/test_install.cpp`.

## Checked (desktop, 31 Dec)

- Photographs old and new from the same places with the debug camera (`DCAM LOOK`), HD Textures on and off, all six skies.
- 3 vs 3 with all NT mods on stages 0, 4, 10, 16 and 21: no crash, no mismatch.
- **Online with the sky on one side only** (tag 2 vs 2, rollback, 100 ms): stages 0, 4, 10, 16, 21 2 of 2 each, 19 3 of 3, no mismatched frame. Nothing in the simulation reads these files. The sun and Earth came
  after the run on stage 4 and change only what is drawn.
- Speed at the user's settings (render scale 5, ray tracing, 180 fps cap), fighters standing still:

| | GPU time a frame | Graphics memory |
|---|---|---|
| Surfaces, stages 8, 16, 4 | the same within the noise | +105, +105, +60 MB |
| Sky, stage 4 | 1.9 to 2.6 ms with, 1.9 to 2.7 without | +87 MB |

Not measured: a busy fight, the other skies' speed beyond Prima Vista's (the same, about +60 MB). Not made: `.astc` files for phones.
