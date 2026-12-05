# Character mods

One folder per character, holding everything it adds to the game as files you can read and edit. Drop a folder in here and it is in the game: `tools/run.sh` builds every folder before the game starts, and a new character gets its own roster slot. Nothing to run by hand.

## The short version

- **Make or edit a character** in the [Move Studio](../studio/README.md): open `studio/index.html` in Chrome, point it at this folder, and save. Then start the game.
- **Models and animations** are made in Blender with the [add-on](../blender/README.md).
- **Install someone else's character:** unzip their folder into `mods/` and start the game. Everything it borrows from the retail game is read from your own disc.

## A character folder

```
mods/<name>/
  mod.json            name, series, code, which body, move names, runtime settings
  avatars/            every menu and HUD picture, as PNGs
  moveset/p_<code>/   the moves: commands, timelines, hits, projectiles (JSON)
  moveset/p_<code>_a/ the assist's moves
  models/             the rig: skeleton, animations, weapon and effect parts
  skins/<skin>/       bodies and weapons that replace the default ones
```

**Bartz's moves from the first Dissidia:** `psprecomp/games/dissidia/tools/d1_moves.py --d1 <Dissidia (2008) ISO> --iso012 <012 ISO>` makes `mods/bartz-dff` from your own two discs: eight moves 012 dropped come back as new abilities. Settings > Mods switches them on and off (next start). Details: [docs/character-mods.md](../psprecomp/games/dissidia/docs/character-mods.md) (*New moves for a retail character*).

A folder with `"kind": "retail"` in its `mod.json` changes one of the game's own characters instead of adding one (the Move Studio's *Save as mod* makes those); its body can be swapped for your own model, and `"skin": "retail"` puts the game's back. A folder whose name starts with `_`, or whose `mod.json` has `"enabled": false`, is never built. `_template/` is the template.

## By hand

```
tools/charmod.py list                    # what's here
tools/charmod.py build noctis            # build one folder into work/mods
tools/charmod.py new terra --like six100 --display Terra --series "FINAL FANTASY VI"
tools/charmod.py avatars noctis --from-picture my_art.png     # cut all menu pictures from one render
tools/charmod.py body noctis             # which body is used, which skins exist
tools/charmod.py hits noctis             # every hit of every move
```

`--like` is the retail character a new one starts from (`fiv100` Bartz, `eht100` Squall, `sev100` Cloud, `six100` Terra, `gst130` Lightning...). Its skeleton, animations, voice and moves are the starting point. Deleting a folder (or setting `"enabled": false` in its `mod.json`) takes the character out of the game at the next start.

**Effects of a copied character.** A character made from a retail one starts with that character's effect packages, and the game plays only one package per id, so a copy that shares a battle with its donor (or follows one) can lose all its effects and projectile visuals. The build therefore gives the extra characters' packages ids of their own (`tools/charmod_fep.py`; the main package and its assist keep the game's assist = main + 2048 pairing). The folder keeps the donor's ids; only the installed files change, and the same roster gets the same ids every build.

**How many fit.** Up to **29 added characters at once**. The character select grids page with `L` / `R` when there are more than fit on one page. Further folders are not loaded; their row in *Settings > Mods* says so. Added characters also work in Story mode (own tile, name, pictures and map face; a `map_face` avatar is optional, the build cuts one otherwise).

## Sharing

A mod folder is data only: JSON, models, skins, pictures, sounds. The build refuses a folder with a script or program in it, so a shared mod can't carry code. Zip `mods/<name>/` and send it. Don't share `.blend` files to install (Blender can run scripts saved in them), and never run a script that came with a mod; nothing here needs one.

**A finished mod on a game with no build step (Android, a release install):** put it in the game's mods folder as
`<mods>/<name>/mod.json` plus `install/` holding the built files at their game paths (`install/obj/...`,
`install/textures/...`). It shows up in *Settings > Mods* and turns on and off from there (next start). Details:
[docs/loose-file-mods.md](../psprecomp/games/dissidia/docs/loose-file-mods.md), "Installed mod folders".

**Share a built character** as one folder that anyone can install from the game, no build tools needed:
`CHARMOD_SRC=<folder with _template/ and the character> psprecomp/games/dissidia/tools/charmod.py --disc <disc0> package <name> <out dir>`.
It holds no roster slot or menu ids (the game assigns them at start) and only the character's own ability rows (`install/abilities.add`,
merged into the game's tables at start), so any number of these folders can be on together and each has its own on/off row in
*Settings > Mods*. Two folders with the same `code` are the one conflict (the later is skipped). Details:
[docs/character-mods.md](../psprecomp/games/dissidia/docs/character-mods.md), "Sharing a built character".

A `"description"` in `mod.json` is shown in *Settings > Mods*. Loose HD pictures in `<mods>/textures/` are added on top of the texture pack you picked (they never replace it).

Or let the game do it: *Settings > Mods > Install Mod (.zip)* / *Install Mod (folder)* takes the mod folder (or a zip of it), a tree of
loose game files, or a zip of PACKAGE.BIN entries named by CRC (`9a5fad56.edat`), and installs it there. Anything with a script or
program in it is refused, and so is a character source folder (build it with `charmod.py build` first).

## ISO patches (.xdelta)

A mod shared as an `.xdelta` patch for the disc image installs as a folder here too:
`psprecomp/games/dissidia/tools/xdelta_mod.py import Mod.xdelta --work <workdir>` (or *ISO patch* in the setup), then a
rebuild if it changes the game's code. Settings > Mods turns it off and on. Details:
[docs/xdelta-mods.md](../psprecomp/games/dissidia/docs/xdelta-mods.md).

## Everything else

Field by field: `mod.json`, the moveset files, every avatar, bodies, weapons (the model and weapons a character wants), every timeline event and how a move fits together: [docs/character-mods.md](../psprecomp/games/dissidia/docs/character-mods.md). What every event does in the game: [docs/moves-and-events.md](../psprecomp/games/dissidia/docs/moves-and-events.md).
