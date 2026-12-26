# Runtime-only data (read from a live 1v1 Quick Battle)

Captured with `tools/fast_start.py 1v1` plus the debug socket (`RAW addr n`) once fight phase 3 was reached.
Raw dump: `runtime-dump-1v1.txt`. Floats are little-endian IEEE.

## Confirmed mode ids
| Mode (`bs+0x4C`) | Meaning |
|---|---|
| 4 | Quick Battle (1v1 and Party); tag 2v2 via the party app |
| 5 | Online Group Battle |
| 1, sub-mode (`bs+0x740`) 3 | World-map event battle starter (`FUN_08917830`); NOT the online lobby (lobby.md section 0) |

## Crit spec block (`*(0x08B4AF14)`, 128 bytes)
Floats from +0x00: 180.0, 1.0, 200.0, 1.3, 600.0, 1.0, 10.0, 0.2.
Bytes at +0x20..+0x26: `40 01 20 40 40 10 40` (crit cap/base bytes).
Then floats at +0x28: 7.0, 2.0, 8.0, 0.1, 0.2; +0x34: 0.065; +0x38: 120.0; +0x6C: 0.15, 0.2; +0x7C: 1.0.

## EX spec block (`*(0x08B4AFA8)`, magic "EXPT", version word 0x20070730)
Floats from +0x10: 30.0, 30.0, then 1500, 2500, 3500 (twice, two tiers of three), then 1200.0 (+0x40).
+0x44: `ff ff 03 00 07 00 82 01 e0 00`. +0x50 starts an "ASSI" sub-block (version 0x20100922):
+0x60 floats: 0.001, 0.3, 3.0, 300.0, 1.5, 480.0, 1200.0, 60.0.

## Rule scalers (battle block region 0x09AFDE40..)
s16 values at 0x09AFDE6E..0x09AFDE98 are mostly 100 (percent scalers, default 1.0x).
Exceptions: 0x09AFDE7C = 2, 0x09AFDE80 = 20, 0x09AFDE82 = 25, 0x09AFDE84 = 10, 0x09AFDE96 = 5.
Constants: 0x08AE7BD0 = 0x1999 (Q16 ~0.1), 0x08AE7BD8 = 8. BRV scale at 0x08AE7CAC = 100.

## assist.bin (singleton 0x08B98FDC, data 0x09A8D828)
Real file size 3620 bytes (member of `general_archive/main/main.bin`; the older raw dump was truncated at 0xE00 and lost the global block).
Layout: u32 version 0x15, u32 N = 31, N x 0x68 rows, u32 M = 126 + M x u16, then a global block of 33 floats (0x84 B, file offsets 0xDA0..0xE24).
Full row field table, the u16 table and every global float: see [ex-assist.md](ex-assist.md) section 1.1.

## Runtime findings (from tag-team.md)

Retail facts collected from runtime notes. Tags: [L] = from the repo doc named; [C] = checked in the Ghidra decompile.

- Model file load: `FUN_08844C14(fileId, heap, flag)` (heap = `FUN_088908E0()`, 0x270800 "FILE" staging heap) registers the file object; `FUN_0884417C(mgr 0x08BAE964, id, heap, 0x264000, 0)` stages the file, builds with `FUN_08845230` into the model pool, frees the staging. Returns existing record if loaded, else a new 0xEC record -> `FUN_08843014` -> `FUN_08845230`. `FUN_08843FBC(record)` = link step (bank +96 via `FUN_088424C4(obj, *record)`, +212 via `FUN_088A39D4`). `FUN_08844520(mgr, id)` unload by id, `FUN_08844588(mgr)` unload all. `FUN_0884318C` (record flag `+8 & 0x10`) / `FUN_08844F50` = other load path. Battle record file list append `FUN_089132A4`. `FUN_0885C40C(block, size, 0x089E076C, 0x40)` heap init. Character table `*(0x089E0000-31824)`. [L: 'Partners of a different character']
- Heaps: model pool `FUN_0888204C(0x780000)` (7.5 MB; `0x08C15F80` / `0x09B90000` in logs); OBJDATA heap `FUN_088820D8(0x41000)` ("OBJDATA" string `0x089C88B8`); persistent manager heaps `0x09944510`, `0x09971160`, `0x099BA640`; staging block `0x095CD080`. Audio string formats at `0x089C8858`. [L]
- Voice / sound: voice table `*(0x089D6D4C)` binary search `FUN_088A4364` (892 records; assist lines = id+50000 via `FUN_08842828`, char-data flag 8); id-range table `*(0x089D6C70)`, count `*(0x089D6C6C)+8`, 28-byte entries via `FUN_088A0BC0(id)`; filled by `FUN_088A3A94` (`voice_load_mpk` / `voice_load_p_<name>.bin`, 12-byte slots). Banks `voice/<lang>/battle/voice_p_<code>_00.scd` and `_a_00.scd` loaded by `FUN_08845230`, registered with `FUN_08842420(obj, name, buf, size, flag)` (`FUN_088A0CB0` alloc, `_0CF8` pointer, `_0D1C` commit); `FUN_08842450` releases. Sound request `FUN_088A24D4`. Sound heap: `FUN_088A0C10` gives allocator `0x09B4CF80` 0x237000 bytes. Sound pool `FUN_088A3E9C` has 2 slots (`0x09B4D418`). [L: 'Voices', 'Findings for later']
- Battle banter (start-of-battle lines): `FUN_08B0E40C(ctx, 2, 0x09AFDFB0, -1)`; per fighter `FUN_08B0D7F4(obj16, actor, 2, 0x09AFDFB0, 0, -1)` picks the line (`FUN_08B009A0`, record name e.g. `la_battle_132`), reads `voice/<EN|JP>/battle/<name>.at3` into a heap buffer (obj+0), binds to a sound object (obj+4, handle obj+8, record obj+12). Played by `FUN_08B0D938(obj)`, freed by `FUN_08B0D8D8(obj)`; ctx objects at ctx+108/+124. [L: 'Entrant's intro line']
- Sprite from package: `FUN_088D08C0(*0x089D7830, 1, 0x216, buf, size)`. [L]
- Menu overlay unresolved calls seen in logs: `0x08A6E870` (desktop) / `0x08A6E740` (RP6), caller `0x0885C6CC`. [L]
- Save: one 0x778-byte record per character from `0x08BAFC90` (same layout as the first 0x778 bytes of the side record). [L]
- World object `0x08BAE9F0`: `+12` (=`0x08BAE9FC`) actor list head, `+20` (`0x08BAEA04`) player pointer; `0x08BAEA08` second pair word; global `0x089D4890`. [L: 'Slot rebuild']
- Effect pack `p_<char>.fep` is the objx `effe` chunk: put into holder by `FUN_0883EB10(holder, ...)` from chunk puller `FUN_088459E0`, handle at holder+32. Bind `FUN_0883EBE4(holder)`; unbind `FUN_0883EC44(holder)` + free `FUN_0883EBB0(holder)`; release at file unload `FUN_08846628`. Effect pool: `FUN_088A5054` (`sceKernelAllocMemoryBlock` 0x3DD000 + handle heap `FUN_08867310`, object `0x09B4D420`); about 1.06-1.17 MB per character. [L: 'Memory for characters loaded mid-battle']
- Handle heap (`FUN_08867310` init, `FUN_088673CC` alloc = first fit from lowest address, handle id = heap+16, `FUN_088674AC` free merges neighbours, `FUN_088676B4` lock (+8 = 1), `FUN_08867718` unlock, `FUN_08867590` compaction: an UNLOCKED block slides down into a free previous one). Measured per mid-battle character: model pool ~2.0 MB, effect pool 1.06-1.17 MB, sound heap (0x237000 = 2.2 MB) voice bank, 16 KB manager heap `0x09971160` (`FUN_0885C40C(block, 0x4000)`) ~0.8 KB. [L]
- Memory-patch map: EU vaddr = file offset + `0x086EB028`; sound heap request site -> `FUN_088A0C10`; effects site (2) -> `0x088A50A8` inside `FUN_088A5054`; FILE heap request `0x088907D0` next to `FUN_088908E0`. [L]
- File record (0xEC bytes): `+52` effect pack, `+96` banks (three 12-byte entries: handle, size, registry index), `+212` sound object, `+224` link use count, `+226` refcount, `+228` bit 0x20 = D_ companion. `FUN_08843F4C(record)` link (0 -> 1 runs `FUN_08843FBC`: pack bind +52, banks +96, sound object +212), `FUN_08843F88` unlink (1 -> 0). `FUN_08844520(mgr, id)`: refcount below 1 -> `FUN_08846628` (model, textures, D_ companion, effect pack, voice). `FUN_088A3A10` + `FUN_088A3998` build the +212 sound object. Fighter constructor raises the use count. [L: 'Memory', 'Voice bank registry']
- Sound bank registry: `FUN_088A0DBC(system = *0x089D6C80, name, data, size, flag)` -> `FUN_088A0EEC`: 32 entries of 48 B, entry keyed by NAME (`p_<code>[se_0]`, `p_<code>[voice]`); registered by `FUN_088424C4(rec+96, objentry)`, unregistered by `FUN_08842650` (each entry `FUN_088A0DFC(system, handle)`, handle -1) then `FUN_0884246C` (free all three). The sound library itself has only 20 slots (flags at `*0x089D6C88 + 104`, `FUN_088A1638` / `FUN_089907F8`); -1 = no slot. The tag team adds ids 20..31 (tag-team.md "Sound banks past the library's 20"). [L]
- SAS audio thread loop `FUN_08991D60` (`FUN_089A5244` = sceSasGetEndFlag wrapper, `FUN_08991000`, `FUN_08991158`). [L]
- Menu persistent party copy: `0x09AFDFCF + 0x38*side` (count, ids at `+6`, jobs at `+11`; same layout as the battle record; what the VS page reads). The battle overlay's team records keep the previous battle's parties until retail rebuilds them after the VS page. [L: 'Round 12 / VS page']
- Animation clip rate: `FUN_0886B344(anim ctx, id)` computes playback rate `60 / length * scale`; an all-zero clip entry gives NaN (stored at motion player `+0x1A0 / +0x1BC`, then root motion and position `+0x110..` go NaN). Motion setup chain `0882F4E4 -> 0886B344 -> 089B0F44 / 089B1848`, transform `089A3868`. The graphics entry (`actor+0x394`) `+12` points at the anim table. Shared graphics pool `0x08C00000`. [L]
- Save area (guest RAM `0x08B80000..0x08C00000`): 0x778-byte character records from `0x08BAFC90` (48 records; `+0` char id, `+1` level, `+0xD5` Adjust Level value (screen shows min(level, adjusted); working copy near `0x08B8C36C`)); older byte table `0x08BCE343 + charId` = adjusted flag. Inventory table `0x08BBE410..0x08BBF800` (id, kind, owned, learned; 4 bytes each), second table `0x08BBF8A0..0x08BBF960`, money / counters `0x08BBF9xx / 0x08BBFA00`, table near `0x08BCCD1A`. A CPU record builder reads only these. [L]
- Character table globals `0x089D7360 / 0x089D7364` (loaded `chrl` table). [L]
- Stage/menu overlay entry points that a 20 Nov function discovery missed (found 4 Dec): `ovl_menu` `FUN_08A18958`, `08A6E740`, `08A6E870`, `08A79780`, `08B01DA0`; `ovl_battle` `FUN_08A3CA48`, `08A43B30`; main `FUN_088F2978`. [L]
