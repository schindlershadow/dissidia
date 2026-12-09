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
