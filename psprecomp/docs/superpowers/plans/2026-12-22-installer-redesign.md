# PC installer redesign: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans. The user chose inline work without subagents.

**Goal:** draw every page of the PC installer in the Android setup app's design language, polished, for mouse, keyboard and controller.
**Architecture:** `ui_gfx` draws (shapes, text, icons), `ui_view` lays out and animates a `ui::Page` made of `ui::Card`s and does hit tests
and focus moves, `setup_main.cpp` keeps the flow and builds one `ui::Page` per screen with an action on each card.
**Tech stack:** C++17, SDL2 2.32, FreeType. **Spec:** `../specs/2026-12-22-installer-redesign-design.md`

## Global constraints
- `runtime/src/hle/psp_savedata_dialog.*` and `psp_settings_render.inc` stay as they are. `setup/install.*`, `setup/extras.*` unchanged unless needed.
- No new dependency. Every CLI option stays. `--headless` output stays the same.
- 60 fps at most, 30 for the ambient motion, 10 while unfocused, 0 when minimised or still.
- Wording follows the Android app where the meaning is the same. Commits build and run.

## Review focus
1. Paths and file names with non-ASCII or broken UTF-8: shown without a crash (test_ui `utf8_broken`).
2. A long path or a word wider than its box: shortened in the middle / broken, never outside the box (test_ui `wrap_long_word`, `elide_path`).
3. More cards than fit: the focused card is always fully visible (test_ui `focus_visible`).
4. Window closed or Esc during a build: asked first, a second close quits (real run).
5. The renderer loses its textures (Windows driver reset, monitor change): text comes back (test_ui `atlas_reset`).

## Tasks
- [ ] **1. Drawing layer.** `setup/ui_gfx.{h,cpp}`, font subset `setup/assets/NotoSansMono-Subset.ttf`, CMake, `tests/test_ui.cpp`.
  `struct ui::Gfx { bool init(SDL_Renderer*); void begin(int w, int h, float dpi); void reset_atlas(); fill, stroke, line, circle, glow, clip, text, width, wrap, elide, icon }`
- [ ] **2. View.** `setup/ui_view.{h,cpp}`: `ui::Card`, `ui::Page`, `ui::View { void render(const Page&, double now_ms); Hit hit(float x, float y); int move(const Page&, int sel, int dx, int dy); bool wheel(float); bool animating; void settle(); }`,
  backdrop, crystal, step track, log, dialog, text field with on-screen keyboard, footer hints.
- [ ] **3. Pages in groups**, each looked at in four sizes next to Android: home and problem; disc, second disc, waiting, browser, folder; options and
  extras (no Android rows); build and log; done and failed; updates, launch check, disc needed; messages, report, interrupted, reset, uninstall.
- [ ] **4. Window and input:** loop, frame cap, hidden and unfocused, renderer fallback, Wayland, high DPI, mouse, wheel, touch, controller, reduced motion.
- [ ] **5. Unpacking window** in the new look.
- [ ] **6. `--screenshots`:** every page and state, each focus, `--shot-size WxH`; warns when text was cut.
- [ ] **7. Tests:** unit tests; `--headless` compared with the old program; real install, cancel, resume, extras, update, uninstall in a new folder with its
  own home; keyboard only; controller only; Windows build under Wine; size.
- [ ] **8. Docs** (`docs/installer.md`) and `installer.version` 1.1.0.
