# Dissidia NT models in 012: per-fighter notes

Builder: `tools/ntmod` (recipes in `ntmod/build.py` and `ntmod/cast.py`), installer `tools/nt_mod.py`. NT assets come from the
user's own NT install and are never committed.

## Unfinished: eht110 (Laguna slot)

NT has no Laguna: he is one of the three veterans NT left out. NT's `character/p_eht110_1p1c` package is still in its files:

- Body: a woman with long dark hair (hair cards, part 24, 61k triangles), large feathered wings (part 18, cloth, 37k
  triangles) and a long skirt (part 19), i.e. Rinoa's look.
- Textures: texture 4 (1024x1024) is a blue Galbadian soldier uniform with boots and buttons, and texture 0
  (1024x2048) a blue-grey uniform/shirt sheet, so the package may carry a Galbadian uniform worth building from later.
- Face: part 13, texture 32; eye caps 20 / 22; hair texture 36.

The recipe (`cast.py` CAST['eht110'], survey draft) is kept but removed from the cast (`del CAST['eht110']`), so 012's
Laguna stays retail. To pick it up: survey `python -m ntmod.survey --nt <NT> eht110 --out DIR` (parts.png /
textures.png), work out which parts form the uniform, drop the wings / skirt / long hair, and restore the entry.
