# RetroAchievements Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Players log in to RetroAchievements in Settings and earn the existing Dissidia 012 set (game 3515) in casual mode.

**Architecture:** A generic runtime module owns one `rc_client_t`: login, game load, memory reads, HTTP through `psp_http` on a worker thread, toasts. The game module calls it once per frame with elapsed game ticks and says when achievements are paused.

**Tech Stack:** C++17, rcheevos v12.5.0 (C, MIT), the runtime's `psp_http`.

**Spec:** `../specs/2026-12-23-graphics-and-achievements-findings.md` (RetroAchievements)

## Global Constraints
- Paths are relative to `psprecomp/`. No Dissidia address or mode name in `runtime/src`.
- `rc_client_set_hardcore_enabled(client, 0)` directly after `rc_client_create`; never called with 1.
- Only user name and token are stored, in `<workdir>/retroachievements.key` with owner-only permissions. Password and token are never logged.
- User-Agent: `Dissidia-Recomp/<psp_release_version()> (<Windows|Linux|Android|macOS>) ` + `rc_client_get_user_agent_clause`. Non-release builds send version `0.0.1`.
- No achievement conditions or game id in our code: the id comes from the hash lookup.
- Off until the player logs in; no network traffic before that.

## Review Focus
- No network, or lost mid-game: play continues with no stall; unlocks still pending when the game closes are lost, and the status row says so.
- Wrong password or expired token: a readable error; the game starts normally.
- `EBOOT.enc.bin` missing or an unknown disc: status "This game disc is not recognised", nothing else breaks.
- Rollback re-simulation: no achievement frame is processed twice.
- Logging out during a request: no crash and no late toast.

### Task 1: Library and client module

**Files:**
- Create: `runtime/third_party/rcheevos/` (tag v12.5.0: `LICENSE`, `include/`, `src/`), `runtime/include/psp_achievements.h`, `runtime/src/psp_achievements.cpp`
- Modify: `runtime/CMakeLists.txt`, `runtime/src/hle/psp_http.cpp` (a caller's User-Agent header replaces the default; it is an installer source, so raise `installer.version` in `release/components.json` above both `main` and PR #256), `release/third_party_notices.py`, `../README.md` (credits)
- Test: `runtime/tests/test_achievements.cpp`

**Interfaces:**
- Produces:

```cpp
namespace psp_ach {
struct Http { int status; std::string body; };
using Transport = std::function<Http(const std::string& url, const std::string& post, const std::string& user_agent)>;
void init(uint8_t* rdram, const std::string& workdir, Transport t = {});  // {} = psp_http; logs in with a saved token
void shutdown();
void login(const std::string& user, const std::string& password);
void logout();
void set_enabled(bool on);
std::string status();                 // one line for the settings row
int frames_due(float& acc, float ticks);
void frame(float ticks, bool paused); // game thread, every frame
std::string game_hash(const std::string& sfo_path, const std::string& eboot_path);  // "" when unreadable
uint32_t read_memory(const uint8_t* rdram, uint32_t address, uint8_t* out, uint32_t n);
}
```

- [ ] **Step 1: Failing tests**, ctest `achievements`, with a fake `Transport` (no network):

```cpp
// game time: 30 Hz logic at 120 fps, 60 Hz menus, 90 fps native
float a = 0; int n = 0; for (float t : {2.f, 0.f, 0.f, 0.f}) n += frames_due(a, t); assert(n == 2);
a = 0; assert(frames_due(a, 1.f) == 1);
a = 0; n = 0; for (int i = 0; i < 90; i++) n += frames_due(a, 60.f / 90.f); assert(n == 59 || n == 60);
// hash = MD5(sfo bytes + eboot bytes)
assert(game_hash(sfo_abc, eboot_def) == "e80b5017098950fc58aad83c8c14978e");   // files holding "abc" and "def"
assert(game_hash("missing", eboot_def).empty());
// memory: the last byte is readable, past the end reads 0 bytes, a crossing read is cut
assert(read_memory(ram, 0x03FFFFFF, out, 1) == 1);
assert(read_memory(ram, 0x04000000, out, 1) == 0);
assert(read_memory(ram, 0x03FFFFFE, out, 4) == 2);
```

  Also: a login writes the key file with the token and without the password; every request carries the User-Agent; no request before a login; a transport returning status 0 leaves `frame()` returning at once.

- [ ] **Step 2:** Build the test. Expected: fails, header missing.
- [ ] **Step 3:** Vendor the library as its own static target; do not define `RC_CLIENT_SUPPORTS_HASH`. Hash with its `src/rhash/md5.h`.
- [ ] **Step 4:** Implement the module. One worker thread with a queue runs requests and always calls the server callback, also on failure. Call `rc_client_set_allow_background_memory_reads(client, 0)`. After login, use `rc_client_begin_load_game` with the hash of `disc0/PSP_GAME/PARAM.SFO` (through the existing disc-folder lookup) and `<workdir>/EBOOT.enc.bin`. `frame()`: when paused or nothing is due call `rc_client_idle`, else `rc_client_do_frame` once per due frame. Write the key file as `psp_spectate_cfg.cpp` does.
- [ ] **Step 5:** `ctest --test-dir runtime/build -R achievements`. Expected: pass. Build Windows and Android too.
- [ ] **Step 6:** Commit: `RetroAchievements: client module (rcheevos 12.5.0), casual mode`

### Task 2: Game hook and settings

**Files:**
- Create: `games/dissidia/runtime/achievements.cpp`
- Modify: `games/dissidia/runtime/framerate.cpp` (`frame_end_hook`, beside `dissidia_cheats_frame`), `cheats.cpp` (note that a cheat ran), `runtime/src/main.cpp` (init / shutdown), `runtime/src/psp_settings.cpp`
- Test: `runtime/tests/test_achievements.cpp`

**Interfaces:**
- Consumes: Task 1
- Produces: `void dissidia_achievements_frame(float ticks)`

- [ ] **Step 1:** Return at once when `dissidia_rb_resim_active()`. `ticks` = `overlay_id() == 1 ? g_logic_step : g_ticks`.
- [ ] **Step 2:** Paused while any of these holds: `dissidia_rb_fight_on()`, `dissidia_ttnet_running()`, `dissidia_tagteam_menu_mode_on()`, FFA or Training running, a cheat used in this run, an xdelta mod loaded. The status row names the reason.
- [ ] **Step 3:** With `PSPRECOMP_ACH_LOG=1`, log processed frames per second. Run menus and a battle at 30, 60, 120 and Unlocked. Expected: 60 +/- 1 in each; 0 in a rollback fight.
- [ ] **Step 4:** Settings > System, section RetroAchievements: On / Off (`achievements`), User Name, Password (masked, logs in on commit, buffer cleared), Log Out, Status. Add new `g_edit` field numbers next to the cloud ones.
- [ ] **Step 5:** Events: unlock shows `Achievement: <title> (<points>)` for 5 s with `ge_draw_toast`; server error, disconnected and reconnected show a short toast. Other events are logged only.
- [ ] **Step 6:** `ctest --test-dir runtime/build -R "achievements|settings_ui"`. Expected: pass.
- [ ] **Step 7:** Commit: `RetroAchievements: settings, toasts and the game-time frame hook`

### Task 3: Live check and docs

**Files:**
- Create: `games/dissidia/docs/retroachievements.md`
- Modify: `games/dissidia/docs/{README,settings-menu}.md`, `docs/ENV_FLAGS.md`, `ARCHITECTURE.md`

- [ ] **Step 1:** With the user's own login: the log shows game 3515 with its title and achievement count. Record both.
- [ ] **Step 2:** Earn one easy achievement on the US disc; confirm on the site that it is a casual unlock.
- [ ] **Step 3:** Check the EU disc's hash. If it is not in the set, say so in the doc and the status row.
- [ ] **Step 4:** Give the user the exact User-Agent to send to RAdmin. The user sends it.
- [ ] **Step 5:** Document rules, pause conditions, what is stored and what is sent. Commit: `docs: RetroAchievements`

Not included: hardcore (not allowed), an achievement list with badges, leaderboard display, unlocks kept across restarts while offline.
