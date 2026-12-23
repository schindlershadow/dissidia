# Touch layout, animation, graphics, tessellation, DLC mods: findings

**Request (23 Dec 2026).** Nothing here is approved or built yet.

| Order | Feature | Verdict |
|---|---|---|
| 1 | Touch: Dodge, Dash, Brave assist, HP assist, EX buttons by default, shown only when usable; editable; floating left stick by default; same for the folding layout | Do it |
| 2 | DLC mods as added skins; sent to other players for the match only | Do it; needs sample mods |
| 3 | Graphics ideas | Spells light the fighters; key light matched to the stage |
| 4 | Animation ideas | Cloth / hair physics where a fighter has none |
| 5 | Stage tessellation | Not recommended; surface relief trial instead |

## Touch (`runtime/src/psp_touch.cpp`)
- The editor already has combination buttons (`T_COMBO`), sizes, opacity, hide, and a floating stick (`option stick=floating`).
- Wide and folding windows have separate defaults and files (`touch_layout.txt`, `touch_layout_tall.txt`).
- `load_layout` lays a saved file over the defaults: new default buttons would also appear in layouts players have edited.
- Moves (`docs/battle-engine/ex-assist.md` 4.1): Dodge R+Cross, Dash R+Triangle, EX R+Square, assists L+Circle / L+Square. EX Mode and a
  fighter's EX move share R+Square, so one button covers both. EX Burst is answered with Square.
- State to read: EX gauge status +0x18 (full = 10000), assist gauge +0x1C (a call needs 5000), EX Mode actor +0x5B2 bit 2. Dodge / dash
  availability is in `FUN_08B313BC` / `FUN_08AB344C`; not traced for display use. Reading only, so online sync is unaffected.

## DLC mods (`games/dissidia/runtime/dlc_import.cpp`, `dlc_mod.cpp`)
- A DLC outfit is a 0x44-byte row in `dlc/obj/dlc_NNNoe.bin`; it overwrites the object table row with the same id (704..958, 255 rows).
- The official DLC uses 43 rows (ids 704..757) and only costume 4. Code and community docs say costumes 4..12 are accepted: 8 more
  per fighter. Costumes 5..12 were not run here.
- Two mods clash when they use the same slot or model name. Added skins need a free row, costume number and model name at install.
- Online packs are accepted only from a compiled-in list with SHA-256 (`net_packs.json`), sent as deltas against retail files, taken out
  after the match. New models have no retail file to be a delta of, so whole files have to be sent.
- The model memory budget must be the same on every machine (multiplayer.md, 11 Dec), or fights desync.

## Animation
- Bodies are already sampled at the full frame rate (frame-rate.md). Vaan and Feral Chaos have no cloth / hair physics data (spring-bones.md).
- Not checked: whether the game blends between moves.

## Tessellation
- Our Vulkan layer has no tessellation stage. Flat walls stay flat when split; it needs height data the game does not have. Ray tracing
  would need the same new shape. Stage light is painted into the textures.
