# Multiplayer modes in the engine

The online / ad-hoc modes do **not** have their own battle engine: they run the same battle (bs, `FUN_0888C4C8` loader,
`FUN_0888BA0C` fighters, `FUN_0888C048` update) and replace **who supplies the pad of each slot**.

| Layer | Where | What |
|---|---|---|
| Lobby / rooms (Communications Mode, Group Battle, Online Lobby) | comm overlay area `0x0890xxxx-0x0892xxxx`, `FUN_08917830` sets mode 1 / sub-mode 3 | create / join room, setup screens, then `FUN_0888964C` + launch |
| Pad exchange | `FUN_0890D664` (role 0, fighters) / `FUN_0890DF58` (role 1, watchers) from the net manager task `FUN_0890E794` | 36-byte records on the wire in retail; our `comm_battle.cpp` replaces them (pad link, rollback) |
| Desync check | `netplay.cpp` | check words the game exchanges, `[RETAILSYNC]` dump |
| Our extensions | `tagteam_net.cpp` (N-player lock-step, 2-10 humans), `rollback.cpp`, `spectate.cpp`, `net_pause.cpp` | see ../multiplayer.md, ../tag-team.md, ../rollback-qa.md, ../spectator.md |

Facts that matter for the engine [L from ../multiplayer.md]:
- the simulation is deterministic lock-step: both sides run identical updates from identical pads; the only exchanged state is the pad (+ periodic check words). Any float-order difference shows up as a desync (see the PPSSPP x86 VFPU notes).
- the slot's brain (`actor +0x5C4`, human flag) decides pad vs CPU AI; online, **both** slot fighters have a human brain on every machine and the local view is chosen by camera code (issue #187 in framerate.cpp).
- Group Battle members that are not fighting are *watchers* (role 1) and follow the leader's streamed pads.

Still to decode (open): the room / lobby state machine (`0x0891xxxx`), the exact wire records, the result sync between machines.
