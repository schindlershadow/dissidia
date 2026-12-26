# Menu sheets: what the UI manager draws in each menu (VR, 23 Dec 2026)

Logged in the running game with `PSPRECOMP_VR_HUDLOG=1` (order, layer, layout, box of every quad once a second). How sheets are drawn: [camera-hud.md](camera-hud.md), "UI manager".

* Every sheet of every menu below has draw order (`+0x15`) 0x96 and layer (`+0x16`) 0. **These bytes do not divide a menu**; the place in the list and the layout id do.
* The menus use the list at mgr+0x24. The pause menu is in the second list, mgr+0x30, drawn after the first.
* Drawn when `+0x17` == 0, `+0x14` & 1, no 0xC, no 0x20, and a texture (`+0x10`) or callback (`+0x1C`). The lists always hold a few such sheets that draw no quad (1A00, 61C, 630 without a question), so "visible" does not mean "on the screen".
* Every draw is 2D (through mode), with no masks and no pictures rendered first. No menu below draws a 3D model.

## Layouts, in draw order
| Menu | Background | Panels and pictures | Text and cursor |
|---|---|---|---|
| Title | 4A00, first node: quad 0 white backdrop | 4A00, first node: the two figures (texture row 200 and on), the logo (above row 200; its letters are quads of their own while they come in) | 4A00, other nodes: copyright line, the cursor's bar with the hand, one node a row |
| Logos before the title | | 4A04, 4A06, no backdrop | |
| Start menu | 1616 backdrop, 161A curve, 1602 pane | 162E logo, 1604 / 1606 silhouettes, 161C mail, bonus boxes and prompts, 1626 MANUAL | 1600: rows, lines, text **and** the player bar in one sheet; 1612: help bar, its text and the hand in one sheet |
| Character Select | 612 backdrop, 61E curve, 614 band | 616 title, 61A prompts, 632 character picture, 636 portraits, 63E frame, 63C name plate | 622 level, 624 name, 610 logo, 638 hand |
| the same, question open | 612, 61E, 614, 616, 61A, 636, then 630: darkens all of these | 634 character picture, 63C | 622, 624, 610, 638 question window, its text and the hand |
| Quick Battle, Player Select | 7200, 720E, 7202 | 7204 title and prompts, 721C picture, 7220 portraits, 7228 frame, 7226 name plate | 7212 level, 7214 name, 720A logo, 7222 hand |
| Quick Battle, settings | 7200, 720E, 7230 the two characters, 7202 | 7204 title, 7236 / 7238 / 723A stage picture and its frame | 7232 rows, 7234 name bands, 7214, 7212, 725A MANUAL |
| Page before a fight (battle overlay, fight phase 0; its first sheet has its own code `08857108`) | 1A00 backdrop and VS card | 1A0E / 1A0C opponent's numbers | 1A02 names and rows, 1A06 prompts, 1A0A music |
| Customization | E00, E40, E02 | E04 title, E3C / E3A / E3E name plates, E0E numbers, E4E chocobo window, E60 MANUAL, E50 message band | E0C: rows and their text in one sheet; E0A help bar and text; E4C message |
| PP Catalog | 2606 backdrop, 261C curve, 2608 band | 2600 title, 2612 | 260C rows and box, 260E |
| Data Config | 2606 backdrop, 261C curve, 2608 band | 2600 title, 2628 MANUAL | 260E / 260C rows |
| Collection > Creation | 7E04 backdrop, 7E08 curve, 7E06 band | 7E00 title, 7E0E headings, 7E14 MANUAL | 7E0A rows |
| Options | 3A02 backdrop, 3A10 curve, 3A04 band | 3A00 title | 3A0A rows, 3A0C |
| Pause menu | 23A is all of it: darkening, title, four rows, rule line, help bar, hand (17 quads) | | |

721A and 721E are taken to be Quick Battle's 630 and 634; no question was seen there. Layouts 72xx are also a summon's sheets in a fight, so they mean Player Select only outside a fight (`vr_hud.cpp` `hud_up`). More families, walked 24 Dec 2026 but not listed sheet by sheet: Story 76xx, Communications 22xx, Catalog and Data Config 26xx.

## Which divide
Character Select and Player Select: one sheet, one purpose. They stand in depth steps in VR (`runtime/vr_hud.cpp` `kCharSelect`, docs/VR.md "Menus in 3D").
The start menu, Customization and the pause menu mix panel, text and cursor in one sheet. The start menu's own rows (Tag Team Battle, Training, Settings) are drawn by our overlay, not by a sheet. So in VR only the backdrop, curve, band and silhouettes stand behind; the rest stays together at the overlay's place (`behind()`).

## A real character model on Character Select
The character there is a flat picture (632), and Look only changes that picture. A model means loading the fighter's package, costume and idle motion each time the cursor moves, a camera and light for it, and the eye pictures a fight uses (a scene pass for both eyes) behind the panel layers. Nothing of that exists on this screen, so it is not a small addition.
