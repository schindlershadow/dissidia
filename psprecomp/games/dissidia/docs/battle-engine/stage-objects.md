# Stage objects: what stands where, what breaks, and the Omega stages

From the decompile (battle overlay at `0x089DD4C0`) and the disc's files. The spectator viewer reads the same files:
`spectator/web/src/iso/stagelayout.js` (formats), `stagetime.js` (state over time), `stageobjects.js` (models and break motions).
Numbers are little endian, positions are in game units, angles in radians.

## Files

| File | What it holds |
|---|---|
| `map/<stage>.gmo` (per stage) | The meshes. **One mesh is drawn by many bones**: a bone's draw-part chunk `0x804E` names it. A reader that keeps one bone per mesh loses most crystals, pillars and platforms. Bone chunk `0x8049` = Euler rotation |
| `map/<stage>.id` | `DES4`: named positions, boxes and the stage's **points** |
| `map/maparc_<stage>_1.mpk` | `<stage>_fobj.fobx` (what breaks and what depends on what), `<stage>.enc` ([intro-camera.md](intro-camera.md)), `<stage>.fin` ([finish.md](finish.md)) |
| `general_archive/main/main.bin` → `objentry.bin` | object id → model stem: rows of 0x44 from +8, u16 id at +0, stem at +0x34 |

### `.id`

Eight u32 counts at +0x20, data from +0x40, tables in this order:

| Table | Row | Content |
|---|---|---|
| c0 `POS_` | 60 | name[0x20], s16 usable +0x20, position +0x24, rotation +0x30 (yaw = +0x34) |
| c1 `BOX_` | 60 | boxes |
| c2 `OBB_` | 96 | oriented boxes |
| c3, c4 | 44, 12 | not needed so far |
| c5 points | 0x4C | name[0x22], s16 part index +0x22, u16 flags +0x24, position +0x28, rotation +0x34 (Euler, Z·Y·X), scale +0x40. Same as the `INS_` bones of the GMO |

### `.fobx`

Table offsets in the header:

| At | Row | Content |
|---|---|---|
| +0x4C | 0x68 | **types**: +0 `objentry` id (-1 none), +4 break mode (0 = cannot break), +0xC delay, +0x18 mode |
| +0x58, 64, 70, 7C | u32 | lists used by the rows below |
| +0x88 | 0x24 | **one row per point**: s16 point, s16 type, s16 alternative `POS_`, u16 flags +0xA (bit 0 uses the `f_` model, bit 1 starts removed, bit 3 comes back), f32 timer +0xC in 1/60 s, list ranges +0x14..+0x22 |
| +0x94 | | groups (ranges + list) |
| +0xA8 | 0x10 | either / or pairs |
| +0xB4 | 0x18 | conditions: target, "on" range (table +0xC0), "off" range (table +0xCC); rows of 8, kind 1 = group, 0 = point |

`f_` models: motions `_010A` / `_011A` / `_000A` = break, `_020A` = appear. They borrow the map GMO's textures.

## State at run time

Manager `0x08B632A0` (created flag `0x08B63290`): +0x34 valid, +0x38 number of points, +0x3C pointer to one u32 per point (0 = gone), +0x110 actor list.

| Function | Does |
|---|---|
| `FUN_08818BF4` → `08819624` | breaks a point |
| `FUN_08818F84` / `08819080` / `08818E48` | shows / removes / removes silently |
| `FUN_08818F00`, `088192C8` | brings a point back |
| `FUN_0881BC9C` / `0881BD58`, `0881BBF4` | point appears / is removed (stage gimmicks) |
| `FUN_0881A2FC` | sets a point and propagates: groups `0881A454`, pairs `0881A594`, conditions `0881AC8C` |
| `FUN_0881A3C8` / `0881A410` | sets without propagation / reads |

Because of the propagation a broken pillar takes the rails and ledges that hang on it along (Planet's Core).
Only Crystal World brings parts back: 115 crystals, each 5 s after it broke.

## Omega stages

`FUN_08B53890` picks the gimmick from the map name's prefix. **The GMO holds every phase at once**; the point flags say which one is there.

| Function | Gimmick |
|---|---|
| `FUN_08B5C674`, `08B5CFA8`, `08B5CD64` | World of Darkness: points 0x58 normal, 0x59 near, 0x5A far. From normal it goes to near when the fighters are closer than cfg+0x2C, else to far; from either back to normal. The fighters are put at (0, 4, 0) and (-2, 4, 6) |
| `FUN_08B52604` | three groups in turn, every cfg+8 seconds, warning cfg+0x2C before (`08B51D20` adds, `08B51B24` removes) |
| `FUN_08B545E0`, `08B547A4`, `08B549DC` | Crystal World's 115 crystals |
| `FUN_08B57884`, `08B563D0` | quake, flash, parts replaced |
| `FUN_08B5EEA8`, `08B60384`, `08B52EE0`; `08B5FCE4`, `08B5F6A4` | other stages, not read in detail |

## In the spectator stream

The publisher sends the point flags as `STAGE_STATE` (0x20, `docs/SPECTATOR_PROTOCOL.md`). Older recordings lack it; there the viewer
works the state out from the breaks' sounds and objects, the timers and the fighters' positions, so a switch can be slightly off.
