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

## 2. Retail facts from runtime/roster.cpp comments
All [L: roster.cpp comments] unless marked. Runtime hook names in parentheses.

### 2.1 Data table loaders (fixed BSS buffers, no bound check)
Each loader copies its table into a fixed buffer once, then registers the pointer with a manager; lookups use the manager pointer and the table's own count
(binary search on the first byte / halfword of a row). Nothing else reads the buffers.

| Table | Loader | Buffer | Row | Size |
|---|---|---|---|---|
| main.bin `objentry.bin` (object list, rows sorted by the u16 id at +0) | `FUN_08847158(mpk)`: with an MPK finds the entry with `FUN_08869AB4(mpk, name)` and copies entry+8 bytes from entry+4; with 0 reads the loose file, max 0x13D30 bytes | 0x09AFEE58 | 0x44 | 0x13D30 B (1,194 records; retail 1,170). Next table (battle.bin `spec`) at 0x09B12B88 |
| battle.bin `wpnp` (summoned / thrown weapon objects) | `FUN_08850AB8` | 0x09B16930 | 0x3C | 84 rows |
| system.bin `chrp` (character parameters, keyed by the charId byte at +0) | `FUN_088B70EC` | 0x09B4D4A0 | 0x90 | 34 rows; the globals at 0x09B4E7C8..0x09B4E857 follow |
| system.bin `ablt` | `FUN_088B1CC0(table, size, mpk)`: 16-byte header {'ABI ', version, count, 0}, 40-byte records sorted by id; copies into a heap block of `size + (808 - count)*40`, stores the block at 0x089D7290 and the records at 0x089D7294; then loads ability.bin from the archive (size 0 = only that) | heap | 40 | 808 records |
| system.bin `chrl` (abilities learned per level) | `FUN_088B6E60`: heap block {16-byte header (count at +8), count index rows {charId, entries, absolute address of the entries, word}, the entries (8 bytes each)}; globals 0x089D7360 (block) / 0x089D7364 (index) | heap | 8 | |

The PSP volatile memory 0x08400000-0x087FFFFF is locked and loaded into by the game (`sceKernelVolatileMemLock`), so it is not scratch space.

### 2.2 Save record and character setup
* `FUN_088CB3B4(charId)` -> index in the 31-entry id list at 0x089CBC98 (-1 when absent). `FUN_088CB164(party, charId)` -> 0x778-byte record or a shared dummy.
  `FUN_088CB1EC` tests "has a record". The battle setter in the menu overlay (0x08A48DB0 / 0x08A491E0) skips a party slot without a record.
  The VS screen and battle setup copy the record's own charId byte.
* Record layout: ability block = record+0x10; 5 sets of 0xC6 bytes (set +0xB6 = owner byte); learned list at +0x3DE (150 x {s16 id, s16 AP, u16 flags}, id -1 = free);
  owner at +0x762, current set at +0x763. Writers of the owner bytes: `FUN_088CBA54`, `FUN_088B83F0`. `FUN_088B7E30` clears a learned row to {-1, 0, flags|1};
  `FUN_088B7ED4` learns an id by writing it into the first free row. `FUN_088AC760` = save object accessor (save object `*(0x089D712C)`, records at +0xF58).
* Per-side controller type = halfword +0xF34 of the setup block `0x09AFB8A0 + side*0x1060` (0 human, 1 CPU, 2 CPU with a recorded play style), set at battle
  start by EBOOT 0x0888BE30 (battle setup 0x0888BC34 stores each fighter's foe in the other's actor +0x300 via `FUN_08836DA4`). `FUN_088F8D34` clears it to 0.
  Battle request type 0 ("own save record") = `FUN_088F9BB0(side, charId, ?, cpu flag)`: sets +0xF34 = 2 only when `FUN_088C04B4(save+0x124A4, charId)` finds the
  play-style record; `FUN_088C04F8` looks the charId up in the fixed list at 0x089CBA68 = {1..22, 24..32}. Strength +0xF38 = `FUN_088C0640(FUN_088CBB3C(block))`;
  `FUN_088C0274(record, block+0xF40)` copies the play style. A charId outside the list stays at 0 (human, no pad); its brain (actor +0x5C4) keeps mode -1 and
  the AI tick `FUN_08A64400` returns at once. `FUN_088C04B4` callers: `FUN_088F5AE8`, `FUN_088F5FEC`, battle overlay `FUN_08AEF78C` (play-style recording).
  Commands the style does not list weigh 0.1 (battle overlay default at 0x08A9806C). (runtime: roster.cpp CPU control fix)

### 2.3 Menu panels bound per charId
* Battle setup panel ("Enter Battle", menu overlay 0x08AA43EC / 0x08AA44AC / 0x08AA46DC / 0x08AA6148): each side binds the big portrait to entity `0x700B + charId`
  and the name plate to `0x704E + charId` (arithmetic over the three free-battle packs). Charid 33 / 34 land on placeholder tiles 0x702C / 0x702D and the first FF
  logos 0x706F / 0x7070. `0x08AA44AC` = player portrait (sprite slot +0, left), `0x08AA6148` = same portrait and plate to slots +1 / +4 (top layer); `0x08AA43EC` /
  `0x08AA46DC` = opponent (slot +8, charId from the opponent settings at panel +1808). Both sides use the same texture, not mirrored. `FUN_088D0984` binds an entity to a sprite.
* Story map party bar (battle overlay `FUN_08B4A1AC`, once per bar update): faces are 64x32 images of `menu_pk_world_map_gim_0.bin` (entity base 0x8800). It copies a
  35-halfword table (0x08B4A7A0: charId -> entity, 0x8805 for charId 1; copy by `FUN_08935524(stack, table, 0x46)`) to its stack and looks up the lead's charId (byte at
  `[[FUN_08916FA0()+1444]]`) and the other four (halfwords behind `FUN_0891705C(FUN_0891702C())+2`). charId >= 35 ends the loop (`slti 35`); index 35 of the copy is stack
  padding. The lead's charId also reaches `FUN_08931A1C`.

### 2.4 Timeline / action engine facts
* Root motion: each tick `FUN_0882F784` adds the delta of the `trans_include` bone into actor +0x140; `FUN_08832EB8(out, actor)` (one caller, actor integrator `FUN_0883AF80`)
  turns it into the tick's world displacement (rotated by the actor's yaw, or by the whole orientation under timeline op 0x0062); the integrator adds it to the move
  vector before floor / wall / body collision. Nothing scales the travel to the target distance: no timeline op or plya field of the 30 retail characters does
  (0x0402 / 0x0811 only turn, 0x0548 adds a fixed-direction velocity), nothing moves an attacker to the target's height either (plya +0x40..+0x5C with flag +0x18 bit 0 are
  camera parameters, written by `FUN_08A60BC8` to the camera at actor +788). Op 0x0402's arg 1 only makes the turn conditional on `FUN_08838074(target)` / `FUN_088360BC`.
  Target position as read by `FUN_08836DAC`; target = `*(actor+0x2FC)`, position at +0x80, height of the feet +0x84.
* Motion index = u16 at +2 of the p_se script row at actor +0x17C (`FUN_0882F0D4` sets it together with the script id at +0x180). Motion time = actor +0x1A8 (timeline
  ticks, 60/s; the ranged dispatcher `FUN_08829930` compares event start / end ticks with it; a restart is a drop of the value). `FUN_08828EEC` = ranged event dispatcher,
  `FUN_08829104` = keyed one (a log of the events that run). Jump table 0x089C7910 (index 0x67 = op 0x0467).
* Touchdown handler of the air states (0x12 / 1; actor vtable +0xC0): `FUN_08833C98(actor, f12)`, reached from `FUN_08833818` once op 0x002D allows landing and the height
  reaches 0. It plays the landing script from `*(actor+0x314)+0xF2` (always 102 `_022A`; every caller of `FUN_08834934` passes 0x66), queues stand (script 1) and sets
  state 0. No move can pick another landing.
* `FUN_08B382B8(actor, input kind, current record or 0)` (battle overlay, called by the command input path `FUN_08B2D664`): start action. a1 is the input kind 0..4
  (0/1 = brave attack, 2/3 = HP attack; the AI helpers `FUN_08B2D80C` / `FUN_08B2D82C` pass 1 / 3), a2 = the record now running (actor +0x101C). It uses the command
  selector `FUN_0884A294(holder, actor, target, kind)` to pick the plya record, handles the landed actor (0x384 & 0x200 -> state 0), stores the record at actor +0x101C,
  plays its script (record +0x1C, `FUN_0882FA10`), queues its exit script (+0x1E) and returns 1. Returns 0 if the record has no script in the actor's script map or the
  actor's gate byte +0x198 has bit 0x80 (and not 0x40). It does not check the comb.
* Actor plya table: actor +0x390 -> +0x88 = {?, count, records of 0x74 bytes}, u16 action id at record +0. Search `FUN_0884808C`; the plya holder global is `*0x089D4974`
  (set to the actor's table by `FUN_08849B50`, which also builds the selector context; context +0x78 = direction bits, used when actor +0x5B0 bit 0 is set).
  Other plya-related globals: 0x089D4968 / 0x089D496C / 0x089D4DA8. Slot choice of `FUN_0884921C`: ground brave 0 / 1 (dir bit 0x80) / 2 (0x100), air brave 3 / 4 (0x20) /
  5 (0x40), HP 6-8 / 9-11; the ability is `FUN_08B33B08(actor, slot)`, its `ablt` record gives the command (+0xC), the actor's comb (moveset +0x8C) the command's steps.
* Chain windows: timeline op 0x0467 {0, ACTION, A, B} (ranged dispatcher, jump index 0x67) points the plya holder at the actor's table (`FUN_08B34DD4`, when actor +0x542 is
  0 / 1), looks ACTION up (`FUN_0884808C`) and adds {record, A != 0, B != 0} with `FUN_08B308D8(actor, record, a, b)` to the actor's chain list (8-byte entries from +0x1028,
  count s16 +0x1068; `FUN_08B30904` clears it; `FUN_08B30898` = current record (+0x1020, else +0x101C); `FUN_08B309C8` = cancel test, reads the list). The list only OPENS a
  chain: `FUN_08A77410` matches a press's command record against the entries with A set, `FUN_08B30930` ("an entry has A") lets a brave press through mid-action,
  `FUN_08848984` lights the input bits. Nothing starts an entry by itself.
* Magi emitters are created by `FUN_08AD0978(record id, owner actor, ...)`: from timeline op 0x0204 (through `FUN_08836CA8`) and from every link child (a1 = the parent
  emitter's owner, emitter +0x108). Chain: `FUN_08AD37A8` -> `FUN_08AD2B84` -> `FUN_08AD0978`. A magi's link_hit only spawns another magi. Projectile hitboxes:
  `FUN_0880B05C` from `FUN_08AD9CE4` / `FUN_08AD7DC4`.
* Hit objects (base `FUN_08807860`): u16 +0x2C kind = 1 melee hitbox (timeline 0x0200, `FUN_0880B8E4`), 2 projectile (`FUN_0880B05C`), 3 stage hazard (`FUN_0880B768`);
  +0x18 / +0x20 = attacking object, whose u8 +0x542 is 3 for summoned / thrown objects (wpnp: Yuna's aeons, Bartz's thrown weapons; owner at +0x5D4).
  `FUN_08807D4C(hit, defender)` returns 0 for invulnerable / already hit / same side. Callers: contact pass `FUN_08809CEC`, melee callback `FUN_088080C4`.
  `FUN_0880AD28(*(defender+0x3AC)+0x28, hit)` registers a landed hit (called by `FUN_088080C4` after the side test): sets the hit's bit in the defender's hit record and
  keeps {hit id, power, owner = hit +0x18}. EX Burst damage `FUN_08808AE8` is applied without that check. A blocked projectile: no damage, no stagger, no reflect.
* Enemy: the fighter's foe is stored in the other's +0x300; `FUN_08AB32B8(actor)` returns it (the lock-on command at 0x08A96F04 "target = enemy" compares with it).
* Dash: the control function `FUN_08B3526C` asks `FUN_08A52FE4(actor)` for the dash type from the equipped dash ability (ground 0x38 -> 2, 0x39 -> 4, 0x3A -> 6; airborne
  0x11B / 0x11C; -1 = none or air-dash count +0x1075 used up). Type 6 -> `FUN_08A50C08(actor, 1)` (state 0x19, vtable 0x08A51490); any other type -> `FUN_08A53290(actor, type)`
  (0x08B368A8: plays script 240 (242 for 0x38/0x39/0x3A, 244 for type 3), counts +0x1075 when airborne, state 0x13 (vtable 0x08A54888) with the type as argument).
  Type 3 comes from a second input `FUN_08B2FBCC(actor, 1)` (0x08B3682C, actor byte +0x197 bit 0x40). `FUN_08A50C08(actor, 0)` (0x08B35F60, R+Triangle, needs ability 0x11D
  via `FUN_08A50AF4`, flies at a kind-6 point; counts an air dash at +0x1076); kind 1 = dodge-derived dash (0x08B36894); the player's control 0x08B368B0 / 0x08B36834.
  The CPU dash is state 0x0D (`FUN_08A59CE0`, scripts 209-212) and calls `FUN_08A53290` (0x08ACBD30 / 0x08ACBD38). EBOOT state switch `FUN_08834C10(actor, state, arg)`.
  Floor height test: +0x3C0; airborne test `FUN_088374B0`.
* Trail slots: timeline op 0x042A {slot, id, bit, scale} (`FUN_08B2E1A8`) sets bit `1<<slot` in the actor's trail mask (+0x6D8; cleared every tick by the timeline
  walker) and stores {id, bit, scale, 0} at actor+0x5D8+16*slot. `FUN_0884E660` (once per frame, after every timeline) starts a trail for a slot that appears (first FEPA
  record with that id whose +0x44 mask has the bit and whose bone is drawn; filter at 0x0884E888) and stops it when the slot goes away or the actor's script changes.
  Per-actor trail state at 0x09B166F0 + 0x48*i: active mask, script id at spawn, 16 effect handles (handle +244 = bone index, -1 not found; +204 = effect object, 0 no
  instance; +208 = actor +0x4C8; +192 = record). Instance alpha applied by `FUN_0894A824`; the ch106 point history is `FUN_089672C4` -> `FUN_0896808C`.
  Show / hide of bones logged around `FUN_088372B0` (show) / `FUN_088372D0` (hide); `FUN_0886CB64` = visibility-table add (first free entry, bone 0xFF, becomes
  {bone, shown 1, alpha 0xFF}) / hide. Bone matrices: libgmo model = `*(*(actor+0x394)+0x0C)`, bones at +0x0C (0x100 B each, count u16 at +0x20), matrix at bone +0x80
  (16 floats, translation [12..14]); visibility count u8 at `+0x8E`; actor +0x330 = model -> world matrix (copy of actor +0x00, `FUN_088344C8`); spring-bone pass `FUN_089B11CC`.
* Other actor fields: actor +0x2F8 -> objentry record, byte +6 = charId; chrp record byte 0 is the charId; EX state actor +0x5B2 bit 2; `FUN_08B34378` = EX trait getter helper
  (also needs the chrp record at +0x5A4).
* Misc: EBOOT `FUN_088A9DE8` = play a FEPA record on a bone (effect); `FUN_088AA5B8`, `FUN_08850888` (not described in the source); heap used by overlay hooks: overlay id 1 = battle
  overlay resident (first word of its window).
