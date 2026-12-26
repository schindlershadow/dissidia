# RetroAchievements

The game can earn its [RetroAchievements](https://retroachievements.org/game/3515) in casual mode. Settings > System >
**RetroAchievements** is on by default, but nothing is sent until you log in there with your own account.

- **Login.** Enter your user name, then your password. The password is used once and never stored; the login token the site answers with is
  kept in `retroachievements.key` next to `settings.ini` (readable by you only) and never goes into a problem report. There is no way to
  earn achievements without an account: every request to the site needs one.
- **All your devices.** With [cloud sync](cloud-sync.md) on, one login is enough: the user name and token (never the password) travel as
  `retroachievements-login.key` in the cloud folder, and a device without a login takes them at its next start or Sync Now. A login you type
  later replaces the one in the cloud. If the site refuses the token (you changed your password), log in again on one device. Logging out
  only counts for that device and stays that way; the copy in the cloud stays for the others (delete the file there to remove it).
- **Casual only.** Their rules do not allow hardcore mode for a recompilation, so it cannot be turned on.
- **The Status row** shows how many achievements you have, or why they do not run now.
- **No connection.** An unlock made offline is sent when the connection is back, as long as the game stays open.

## When achievements pause

| Reason on the Status row | When |
|---|---|
| Tag Team | Tag Team, Teams and Free-for-all, offline and online |
| Training | our Training mode |
| online fight with rollback | 1-on-1 online with rollback |
| a cheat was used | from the first cheat until the game is closed |
| a code mod is on | an xdelta mod that changes the game's code |

Texture packs, character models, widescreen, frame rate and the other picture settings do not pause them.

## How it works

`runtime/src/psp_achievements.cpp` runs the official [rcheevos](https://github.com/RetroAchievements/rcheevos) client
(`runtime/third_party/rcheevos`, see its `VERSION.txt`); `games/dissidia/runtime/achievements.cpp` decides when it pauses.

- The site knows the game by a hash of `PARAM.SFO` and the disc's encrypted `EBOOT.BIN` (`EBOOT.enc.bin` in the game folder). The US disc
  is `12c89cbee6684728e3a15bb4988b5f5a`. Other discs have another hash and may not have a set ("Status" then shows the site's answer).
- Achievements count 60 frames per second of game time at every drawn frame rate. Frames replayed after a rollback are not counted.
- Web requests run on a worker thread; a frame never waits for the network. A build without mbedTLS cannot log in (https).
- The site identifies the program as `Dissidia-Recomp/<version> (<OS>) rcheevos/<version>`.

| Option | Effect |
|---|---|
| `PSPRECOMP_ACHIEVEMENTS=0` | off (the saved setting `achievements=0\|1` wins) |
| `PSPRECOMP_ACH_LOG=1` | log achievement frames per second every 5 s (60 at full game speed); also the events that show no message |

Test: `ctest -R achievements` (a fake server: login, unlock, pause, log out while a request runs, no connection, hash, frame count).
