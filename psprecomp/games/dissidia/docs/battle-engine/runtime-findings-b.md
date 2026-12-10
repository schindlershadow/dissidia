# Retail facts collected from the runtime docs (batch B)

Retail-game facts moved here from `docs/roster.md`, `runtime/roster.cpp` and the other runtime docs. Everything is tagged
[L] (from a repo doc or log) unless noted. Our own hooks are named only as "(runtime: file function)" to help find code.
Sections are per source doc.

## 1. charId-indexed tables and the character roster (from roster.md, roster.cpp)

Retail has 32 playable charIds (1..32), id 33 is a half-used spare (object-table entries carry charId 34 [L: roster.md]).
Code strings are 8-byte NUL-padded ids (`fiv100` = Bartz) spliced into asset paths `obj/p_%s_1p.gmo`,
`menu/JP/.../p_%s_1p.gim`, `voice/.../voice_p_%s_00.scd` [L: roster.md]. Overlays load at 0x089DD4C0; file offset =
vaddr - 0x089DD4C0 + 0x54 (a `work/OVL_*_APP.bin` without the header: vaddr = 0x089DD4C0 + file offset) [L].

### 1.1 Per-charId tables (35 slots unless noted)

| Address | Module | Indexed by charId | Elem | Notes |
|---|---|---|---|---|
| 0x089D6CA8 | EBOOT | voice bank code strings, read by `FUN_088A3A94` | 4 (ptr) | the loader fills 35 x 12-byte voice slot records in a caller buffer; loop bounds `slti 0x23` at 0x088A3BBC / 0x088A3C08 / 0x088A3C78 |
| 0x08AFBC68 | battle | story / encounter face-in names, used by `FUN_08AF6B70` (refs `lui`/`addiu` 0x08AF6D00 / 0x08AF6D18, patched pair in the runtime 0x08AF6CAC / 0x08AF6CC4) | 4 (ptr) | |
| 0x089EA3C0 | menu | arcade last-chara gim names, `FUN_089E9EB4` (`lui` 0x089E9EC4, `addiu` 0x089E9ECC) | 4 (ptr) | |
| 0x089EC568 | menu | arcade select `p_%s_1p.gim`, `FUN_089EA4D0` (refs 0x089EA4D4 / 0x089EA4DC); charId comes from the caller, unbounded | 4 (ptr) | |
| 0x08A544E0 | menu | charId -> name text record (refs 0x08A541A0 / 0x08A541A8, guard `slti 0x23` at 0x08A54194) | 4 | |
| 0x08AFB6E8 | battle | Opponent Info name text ids: two u32 per charId (id, alt id), -1 = none; read by `FUN_08AF8F58` and `FUN_08AF9C6C` (refs 0x08AF90F0 / 0x08AF90F4 and 0x08AF9DB0 / 0x08AF9DB8) | 8 | 35 rows, no bound check; the alt column is chosen by a flag of the record |
| `FUN_08A85ECC` -> 0x08A864D0 | menu | Quick Battle grid record; halfword at +8 is the tile id | 12 | 33 rows. Callers bound charId with `slti 0x21` at 0x08A7F30C and 0x08A8019C |
| `FUN_08A85ED8` -> 0x08A8665C | menu | second grid table, directly after the first | ? | callers 0x8A81BB8, 0x8A81FB8, 0x8A8255C, 0x8A82F94 |
| 0x08A87C82 | menu | 34 tile sequence ids of the grid | 2 | fixed 34-tile layout |
| 0x08A54638 | menu | 36-word table copied to the stack by the info panel `FUN_08A54028` (portrait) | 4 | id >= 35 shows no portrait |
| ~0x08A6CAD0 | menu | party panel portrait table, 6 bytes per charId (users 0x08A6BF3C / 0x08A6C098 / 0x08A6C450) | 6 | |
| 0x08AA8864 | menu | 10-byte record per charId (index charId - 1): sprite frames of the two portrait layers (+0/+4 node S+168, +2/+6 node S+172) and a value kept at S+7780. Read by both player-side setup-panel binders 0x08AA44AC and 0x08AA6148 | 10 | records for charIds 1..32 only (24..31 repeat Warrior of Light); the opponent-side binders do not read it |
| 0x089CBC98 | EBOOT | per-character save record id list, 31 entries; record = 0x778 bytes at `*(0x089D712C)+0xF58` | 0x778 | `FUN_088CB3B4` = id -> index, `FUN_088CB164` = record (unknown id returns a dummy record); unlock flags live here |
| 0x089D7BE0 | EBOOT | table of 20-byte entries, -1 terminated, no free room | 20 | |
| 0x08B009FC / 0x08B04510 / 0x08AE4568 | menu | Customization pictures: binders pick `base + charId - 1` with base 0x0C2A (strip), 0x0C09 (plate), 0x0C4B (tile) | | binders `FUN_08AE3B14` (charId a3: strip, plate), `FUN_08AE10B8` (charId t0: tile), `FUN_08B03FF8` (charId a2: strip, plate), EBOOT `FUN_088D5638` (charId a0 and t3, table t0; skips ids >= 35). Entity ids = 0x0C00 + entry in `menu/menu_pk_customize_gim_0.bin` (146 entries): strips 42..74, plates lpk 9..41, tiles 75..107 (33 pictures each, charIds 1..33) |

The overlays contain 36 `slti reg,reg,0x23` charId-validity sites (0x089F4E88 0x089FAC14 0x089FC410 0x089FC458 0x089FE908
0x08A05094 0x08A1BE20 0x08A4CABC 0x08A53FD4 0x08A54194 0x08A6A074 0x08A6A8DC 0x08A6AA14 0x08A6AD88 0x08A6BEE8 0x08A6C044
0x08A6C3FC 0x08A802D8 0x08A803E4 0x08A80474 0x08A8169C 0x08A8170C 0x08AB1C94 0x08AE4474 0x08AF35AC 0x08B16B64 0x08B17360
0x08B3294C 0x08B35E48 0x08B36214 0x08B386CC 0x08B38868 0x08B3A704 0x08B3AAB4 0x08B40954 0x08B40FD0). Classified [L: roster.md]:
* loops over fixed 35-element arrays or 35-bit sets (id >= 35 is simply not visited): 089F4EDC 089FAC68 089FC464 089FC4AC
  089FE95C 08A050E8 08AE44C8 08AF3600 08B16BB8 08B173B4 08B329A0;
* validity checks in front of code that only calls `FUN_088CB164` / `FUN_088CB3B4` or stores / compares the id: 08A1BE74 (settings
  validation, resets id to 1) 08A4CB10 08A6A0C8 08A6A930 08A6AA68 08A6ADDC (party panel) 08A8032C 08A80438 08A804C8 08A816F0
  08A81760 08AB1CE8 08B36268 08B38720 08B388BC 08B3A758 08B3AB08 08B409A8 08B41024;
* guards of code that indexes a per-charId table (see the table above): 08A54028, 08A6BF3C, 08A6C098, 08A6C450;
* unclassified: 08B35E9C compares a value returned by `FUN_08912AE8`, probably not a charId.

Other fixed-capacity retail structures [L: roster.md]:
* `FUN_088D5AC8(buf, 0x23, ...)`: builds the unlocked character id list, capacity 35; Quick Battle's buffer is a field of the
  select screen struct (`this->0x14C + 0x974`, capacity `ori a1,0x23` at 0x08A87AA0, other live fields follow at +0xA8C).
* Package file index: `FUN_08871938` reads it into a fixed BSS buffer `0x09B26BC0`, size 0x20F8C (next global 0x09B47B50). Only four
  functions reference it: the loader, `FUN_08871674` (count = `*(u32*)(base+8)`), `FUN_08871684(idx)` (`&entry[idx]` or 0),
  `FUN_088713E4(obj, path)` (by-name lookup: CRC through `FUN_08871288`, binary search with `hi` starting at `count`, then a
  one-entry cache in `obj+8` / `obj+88`). The lookup may read `entry[count]`. The entry count is a u32 in the file header.
  PACKAGE object table: sector 4 (crc 0x93307C1C), entries at 0xA0A8, 1172 entries of 0x44 bytes, charId at byte 6.
* Objentry record (0x44 B): name at +0x24 (16 bytes, finds the body GMO), file stem at +0x34 (16 bytes, `p_fiv100`,
  `p_fiv100_w`, `p_fiv100_a`). The engine builds `obj/<stem>.objx` (the body's move / motion script) from the stem and the body
  object constructor `FUN_0883975C` copies it to `this+0x4CC`. Without a stem the actor has no script and never acts.

### 1.2 Quick Battle select grid (menu overlay) [L: roster.md]
* A fixed 10 x 4 matrix, cell = row * 10 + col. Cell records at `*(obj+0x28)+0x678+8*cell` (40 max):
  `{u16 flags (bit0 = active), u16 slot, u16 charId, u16 pad}`. The d-pad helper 0x08A7FC68 tests the active bit of
  `row*10+col`. `FUN_08A7F2B4` finds the cell index whose table tile matches an id.
* Slot -> cell (`FUN_08A7FB00`..): `cell = slot + 2`, `+2` more when `slot >= 6`, `+2` more when `slot >= 26`. Slots 0..5 = row 1 cols 3..8,
  6..15 row 2, 16..25 row 3, 26..31 row 4 cols 3..8 (cells 32..37). Slots 32 / 33 fall on cells 38 / 39 where the random "?" tile goes
  when 32 characters are listed. The list is compacted: only unlocked characters take a slot, in list order.
* Free cells 0, 1, 8, 9, 30, 31 have no sprite; cells 0/1 sit under the hand cursor, 8/9 under the big art.
* Screen struct S = `*(obj+0x28)`, 0x7DC bytes from `FUN_0885C6CC` in the init function `FUN_08A80D8C` (`ori a1,zero,0x7DC`).
  Fields: +0x404 pointer A to the layout's sheet array, +0x408..+0x58F handles H[98], +0x590 text base, +0x594 name text handles (20),
  +0x5F4 sheet base index, +0x5FC / +0x600 first-visit record and slot, +0x678 cells, +0x974 list buffer, +0xA8C live fields.
  (See also menu-quickbattle.md 10.2.)
* The tile image of slot s is NOT in H: it is bound on sheet object `A[S[0x5F4] + 2 + s]` by `FUN_08A7FB54` -> `FUN_088D0984(heap, sheet, byte, frame)`
  (frame = `lhu 0x36(*(obj+0x1c)) + record.f0`). `H[20+s]` is only a node (`FUN_088DAA40(sheet, quad 0)`), positioned from layout quads through
  the table at 0x08A86218 (`FUN_08A85E74`) and `FUN_08A7F398`.
* The 98-entry sprite creation table is at 0x08A85EE8 (`FUN_08A85E68`): entries {quad/frame, sheet idx, quad idx, flag}; entries 20..53 = slot tiles,
  59..90 = backdrops on one shared sheet. Count test `slti 0x62` at 0x08A82060, 0x08A8212C, 0x08A81C24.
* Layout data: SEQ pack `menu_pk_upper_chara_select_seq_0.bin` = 0x24-byte header then 0x20-byte quad records
  `{u16 x0,y0,x1,y1; 8 zero bytes; 4 x RGBA}`.
* Sites using H with a variable index: 0x08A7EC34/EC50, 0x08A7F410/F438/F454, 0x08A7F628, 0x08A80ADC/B10/B30, 0x08A80B94, 0x08A81C18,
  0x08A82058/20CC/20F0/2104/2120, 0x08A84E94/EA8/ED4/EE8 (H[0], H[1]). Fixed-index uses 0x410..0x4F4 are about 60 sites in 0x08A7E000-0x08A86000.
* Other functions: `FUN_08A84FD4` layout, `FUN_08A80A4C` check per tile, `FUN_08A810A4` selected animation, `FUN_08A7EB80` teardown, `FUN_08A81BB8`
  (slot 0 under the hand, S+0x600), `FUN_08A812FC` (a side's first visit), `FUN_08A8019C` / `FUN_08A7F30C` (grid callers of 08A85ECC).
  Runtime hooks: roster.cpp `grid_table_hook`, `grid40_install`, `layout40`.
* Sprite node `FUN_088DAA40` (88DA8E8 = tile definition of a sheet as `FUN_088D0700` does for layout sheets, `FUN_088D107C(heap,0,0)` = pool sheet,
  `FUN_088DA060` node destroy, `FUN_088DAB44` sheet destroy, `FUN_088D9B84(node, m)`); node fields: +0x20 flags (8 = shown),
  +0x24 owner sheet, +0x28 colour, +0x3C / +0x40 links.

### 1.3 VS screen (battle overlay `FUN_08AF6B70`) [L: roster.md]
For each of the two sides it issues these loads through `FUN_088D0810(.., path, ..)` (always, no skip on charId); the code string comes from the 0x08AFBC68 table:

| Request (code `<c>`) | Handle slot | Content |
|---|---|---|
| `menu/JP/common/chara_name/p_<c>_name.gim` | obj+4+4*side (a2 0x1A04) | 128x32 name text |
| `menu/JP/story_mode/chara2/p_<c>_1p.gim` | obj+0xC+4*side (a2 0x1A08) | 64x64 opaque face tile |
| `menu/JP/common/chara_face_in_name_r/p_<c>_face_in_name_r.gim` | obj+0x18+4*side (a2 0x1A02), only for the assist character (record halfword +8 >= 0) | 128x32 assist strip |
| `menu/JP/battle/encount/encount_text_tim2/encount_<c>.gim` | later (a2 0x226), opposing side | encounter text |

`p_<c>_face_in_name.gim` (via `FUN_08B558F0`) is the battle-prep / story strip, not used here. The string says `JP` while the package keeps the name text only
under `menu/en/...` on the EU disc. A missing mods file falls through to PACKAGE.BIN. The per-side team struct byte 0 (charId; 0xFF = empty) is
what the record builder at 0x08AF8870 and the VS builder test; party setters 0x08A48DB0 / 0x08A491E0 only fill it for a charId that has a save record.
Team structs are visible at 0x09AFB8A0 (per-side battle setup `0x09AFB8A0 + side*0x1060`). A per-side record is `34 1 0 1 -1 0 3 0`-shaped (charId, ..., halfword +8 = assist).

### 1.4 Opponent Info "Target" name [L: roster.md]
Made by the battle overlay (`FUN_08AF8F58`, `FUN_08AF9C6C` for the second layout) after building "Lv%d" with sprintf (`FUN_089347E8`): it reads
`*(0x08AFB6E8 + charId*8 + alt*4)` and, unless -1, creates the text with `FUN_0887B3EC(obj, 1, 0, id, 0, 0)`. Kind 1 = a record of the battle text bank
(ids 0..0x3E = names and alternative names), kind 0 = a UTF-16 buffer drawn through `FUN_0887D868`. Size, colour and position come from the layout.

### 1.5 Abilities screen, ability ids [L: roster.md]
* Ability id = `(owner charId << 8) | n` (0x40nn = shared supports, owner byte 0xFF). `ablt` record (system.bin): owner byte +0x1B, +2 = record of
  `ability.bin` (name), +4 = record of entry 0 of `text/<lang>/mess_pk_customize_ability_0.bin` (help). 808 records in retail.
* The menu overlay list builder `FUN_08AD6698` takes `ablt` records whose owner byte equals the edited charId (`*(P+0)`,
  `P = *(*(0x08B01CF8)+0x140)`) or 0xFF and that the learned list (`P+0xC80+0x3DE`, accessor `FUN_088B8414`) holds. Equipped slots compose
  `(set+0xB6 << 8) | n` (`FUN_088B7A88` / `FUN_088B7AB8`). HP-attack check: `FUN_08AD11BC` (only listed entries). The screen commits through
  `FUN_08AF3ECC` into the record `FUN_088CB164` returns.
* Character record (0x778 B) fields: byte 0 = charId; ability block at record+0x10: +0x762 and the +0xB6 of each of the 5 sets (0xC6 bytes each);
  learned ids at +0x3DE (150 x {s16 id, s16 AP, u16 flags}).
* Loaders: `FUN_088BA88C` -> `FUN_088B1CC0` (`ablt` loader) finds member `"ability.bin"` (string at 0x089CB778). It allocates
  `size + (808 - count) * 40` bytes, so more than 808 records overflow. `chrl` / `amas` are copied into heap blocks of their own size
  (`FUN_088B6E60`, `FUN_088B1B20`). `FUN_0887AC70` copies a pack member into a heap block (text object 0x09B49108).
* Callers that read the record of every learned / equipped id without a null check: `FUN_088B5254`, `FUN_0884921C` (battle use of an equipped
  slot; an id matching no comb record does nothing), CPU pick `FUN_08AB7F40`.
* Boot: `FUN_0893354C` reads main.bin (max 0x180000 bytes) and main_lang.bin (max 0x80000 bytes) into one 2 MiB block; larger fails the size check.
* Text packs: plain layout = u16 count, u16 record starts in words (records start below 64 Ki words); OFF4 layout = "OFF4", u32 count, u32 offsets
  in 4-byte units, records {u32 byte length, units}. Readers: `FUN_0887A8F0` tests the magic, `FUN_0887A800` returns a record's offset; accessors
  `FUN_0887B3EC / B500 / AD78 / AEAC / AFBC` all use it. XOR key `KEY[(record + position) % 16]`. `FUN_0887B260` allocates the file size and decodes every
  entry with `FUN_0887A6A0`. The help pack is loaded by path at 0x08B0145C in `ovl_menu_FUN_08AF7AEC`. Retail help entry 0 = 128,302 B (plain),
  entry 1 (153 KB) = OFF4 move-detail texts that `ablt` does not reference.

### 1.6 Save data [L: roster.md]
Memory card save `ms0/PSP/SAVEDATA/ULES01505GameData00/DISSIDIA.BIN`: save object `*(0x089D712C)`, from +0xF08 a 0x3ECC8-byte block; the 31
character records start at +0xF58 (0x778 each); game name at `*(0x089D6010)`. `FUN_088CB210` creates the 31 records (called by `FUN_088AB800` for
New Game and for a save reset). Profile header copy at `+0x1FDD8` (0xE8 B, see lobby.md).

### 1.7 Model memory [L: roster.md]
* Character model staging: a 0x275800 block (staging + 0x11800) taken from the main BSS heap by `FUN_0888204C`, made a heap by `FUN_0885C40C`.
  `DAT_089D4960` is the model manager; `FUN_0884417C(mgr, id, heap, size, 0)` registers a slot, `FUN_08843014` allocates `size` bytes top-down, reads the
  file there and frees it. Slot size is the constant 0x264000 (2,506,752 B; `lui 0x26 / addiu 0x4000` in battle overlay `FUN_08B45310`, ids 0x54E, 0x134, 0x408, 0x548).
  It is per file (gmo, objx, `_a`, `_w`, ... are staged one after the other). The largest retail GMO is `p_thr200_1p.gmo`, 2,280,840 B.
* `FUN_0888204C(0x780000)` at game start returns the battle model pool (heap object 0x08C15F80, used bytes at heap+8). Retail models fill ~0x77Fxxx of
  0x780000. Heap allocator `FUN_0885C6CC`. Heap block calls: `FUN_0888204C/208C` block, `FUN_0885C40C` sub-heap.
* Game-start heap layout used by the host: `0x09B80000-0x0B800000` (28.5 MiB) holds UserSbrk (64 KB), the model pool, model file heap and the effect
  allocator (first fit); image end is 0x09B80000.

### 1.8 EX Mode parts and traits [L: roster.md; see also ex-assist.md]
* EX flag = actor +0x5B2 bit 2, set by `FUN_08ACAFAC` (applies chrp +0xC trait flags 2 / 0x10 / 0x800; plays script 3000 = `_170A` phase 3 only when activated
  while being hit = EX Revenge), cleared by `FUN_08ACA77C`. `FUN_08ACB208` (per-frame EX manager) calls `FUN_08ACA4D8(on)` after the activation flash
  and at the end; that swaps the EX parts (`FUN_08ACAC60`) from the system.bin chrp row (actor +0x5A4): +0x18 = 18 x s16 draw bones shown outside EX
  (hidden in EX); +0x3C = 18 x s16 draw bones shown only in EX (+0xC bit 0x100000 = pairwise swap, Vaan).
  Retail rows (hidden / shown): Squall [48 Revolver]/[49 Lionheart], Cloud [51]/[52], Gabranth [54]/[52,53], Tidus [40]/[41], Lightning [46]/[53], Tifa []/[55],
  Prishe []/[40], Bartz [72 short cape]/[73 long cape, 74 star over his head on bone `star`, animated in all 84 motions].
* Also plays a common effect (id at actor +0x390 -> +0xC -> +0x38) and instantiates the character's FEPA records with +0x34 == 2 and +0x64 == 0 for the EX
  duration (no retail character has such a record). EX trait getters `FUN_08B343D0`..`FUN_08B3476C` test chrp +0xC bits while in EX; no retail EX trait
  gives projectile immunity.
* `FUN_08807D4C(hit object, defender)` = "may this hit object hit this defender"; called by the contact pass `FUN_08809CEC` and the melee hitbox callback.
  Hit object kind = u16 +0x2C (kind 2 = magi projectile hitboxes, `FUN_0880B05C`; 1 = melee; 3 = stage hazards); attacker (+0x18 / +0x20) kind = u8 +0x542
  (3 = wpnp summoned / thrown objects). EX Burst direct damage is `FUN_08808AE8`.
* `FUN_0880EA20(spring data, gmo model, actor)`: the last pass that writes model-space bone matrices (cape physics) before drawing. Per-actor time step
  `FUN_08838300`. Visibility table at `*(actor+0x394)+0x10C`: entries {bone, shown, alpha}; alpha 0xFF = opaque pass, 1..0xFE = translucent pass
  (`FUN_0886ADBC`), 0 = not drawn. actor +0x330 = facing.
