# The victory and defeat scene

Used by the spectator viewer, which cuts a recording at the decision and plays this scene itself
(`src/session.js` `findDecision`, `src/ui/matchview.js` `showEnd`, `src/view3d/index.js` `victorySample`).

## Order after the deciding KO

About 3 s of slow motion, 5.6 to 6 s after the KO the scene, then the result and the notes the player clicks through (5 to 60 s in recordings).
The battle music stops at the KO, or at the end of an EX Burst that kills.

The winner can still start an EX Burst on the beaten foe (match 78: 0.3 s after the KO). It plays in full before the scene, and the viewer shows it to its end (`src/session.js` `BURST_START`: any burst that begins before the game's scene would).
Until Dec 2026 the publisher stopped 5 s after the KO even inside such a burst; now the 5 s count from the burst's end (`spectate.cpp`, `burst_hold`).
For older recordings the viewer takes the missing rest from the character's recorded burst (`spectator/web/src/fx/burstfinish.js`), so the button presses in that part are not the player's own.

## The scene (`FUN_08B0A090`, loop `FUN_08B070B4`)

* **Place:** `<stage>.fin` (in `map/maparc_<stage>_1.mpk`, or `finish/<stage>.fin`): magic `FIN `, count at +8, u32 ids from +0x10 = rows of the
  `.id` file's `POS_` table ([stage-objects.md](stage-objects.md)). One usable row is picked at random; without any, (0, 0, 0) with yaw 0.
  Most stages have one spot, World of Darkness has three (42, 79, 95); `two05` has no file.
* **Who:** the side of the machine that plays. Won: the winner plays script **1200** with camera motion **2220** of his own `d_<code>` rig
  ([intro-camera.md](intro-camera.md)). Lost: the loser plays **1210** with **2230**. The other fighter is hidden.
* **Camera:** translation(spot) · rotationY(yaw) · rig.
* **Banner, then music and voice:** after 50 frames the VICTORY / DEFEATED banner plays (`FUN_08B17078` / `08B170C0`, object at +0x60). When it is done
  (+0x88 no longer 1) `FUN_08B08B6C` shows the caption and `FUN_08B098E4` starts the fighter's line. `FUN_08B09D88` → `08B097D0` chose the music, `FUN_08B09844` starts it with the scene.

| `bgm_entry` id | File | When |
|---|---|---|
| 63 | `Win_H.at3` | won, hero side (actor +0x5A4) |
| 64 | `Win_B.at3` | won, villain side |
| 65 | `Lose_B.at3` | lost |

The pose's own sounds and voice are in the character's timeline of script 1200 (ops `0x303`, `0x315`).
A motion's range (GMO chunk `0x80B1`) is {loop start, end}, not {start, end}: it plays from frame 0 and goes back to the loop start after its end. Script 1200 (Bartz 92-172) plays its pose once in frames 0..92,
then the idle tail 92..172 over and over; recordings show the motion clock go from tick 342 to 184. The same holds for the camera (140-400: 140 frames towards the winner, then a round of 260 without end) and for every other motion with a loop start.

## The line he speaks

`FUN_08B09B04` loads `voice/<lang>/battle/<name>.at3` ("FINISH_VOICE"); the winner's line comes from `FUN_08B009D4`, the loser's from `FUN_08B00A04`, the intro's from
`FUN_08B009A0`. All three call one picker, `FUN_08B00B2C(occasion, actor, rule kind, match-up 0x09AFDFB0, flag, opponent's character id)`.

Its table is per character: `voice/<lang>/voice_load_p_<code>.bin`, also inside `voice/<lang>/voice_load_parameter.mpk`. `VOLD`, u32 count at +8, rows of 24 bytes from +0x10
(at run time objdata, actor +0x390, +0xD4):

| At | Type | Content |
|---|---|---|
| +0 | char[16] | line name, e.g. `cl_battle_27` |
| +0x10 | s16 | caption text id |
| +0x12 | s8 | volume in percent |
| +0x13 | s8 | occasion: 0 intro, 1 won, 2 lost |
| +0x14 | s8 | condition |
| +0x16 | s16 | the condition's value |

It tries in this order and picks evenly among the rows that fit: 6 = this opponent (value = character id); 7 / 8 = place in a party; then by rule kind (`0x09AFDE50` byte 0):
kinds 0, 1 and 5 (story, colosseum, arcade) use condition 0 = level difference (0 more than 8 above, 1 about equal, 2 more than 8 below, 3 a special case: for a win, status +0x28 bit 4),
the others condition 5 = none; 5 is also the last resort. On the disc every character has 8 victory lines, 5 of condition 0 and **3 of condition 5**. Versus and online fights use those three.
Exceptions: `org210` has one line, `sev120` no table.

The viewer does the same in `spectator/web/src/audio/victoryline.js`. Two differences: the line starts at a fixed 2.5 s, since the banner's exact length has not been read,
and there is no caption, since the text bank's file has not been found.
