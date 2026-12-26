# PC installer redesign: design (approved 2026-12-22)

**Why:** someone who uses the Android setup app and the PC installer should see one product. Same design language, not a copy: made for
mouse, keyboard and controller on a wide window.

**Approaches**
- SDL shapes (picked): `SDL_RenderGeometry` with anti-aliased edges, text and icons rasterised by FreeType at the real pixel size into one
  atlas. Without a GPU driver SDL's software renderer runs the same code (background cached and still). Smallest effort, one path.
- OpenGL plus a fallback: a second drawing path to write and test, for no visible gain.
- Software picture at full size: safest, but animation takes processor time from the build (188 ms a frame at 1080p uncached).

**Goals:** all pages of the wizard, the first-start unpacking window and the update check before the game starts (`--launch`) in the new
look; sharp from 1280x720 to 4K; mouse, keyboard and controller each enough alone; extras from the one shared list.

**Behaviour changes the user approved:** cancelling a build asks first; an interrupted install offers Resume and Start over; Check for
updates before the game is installed; the log opens inside the installer; the mouse moves the one highlight.
**Asked for with the approval:** very polished; do not forget the updater that runs before the game; the Android version options are
hidden on PC for now (one constant turns them back on).

**Not goals:** the runtime's in-game menus (unchanged files), new dependencies, new install steps.

**My calls**
- Layout unit `u` = min(fit, max(display scale, 0.85 fit)), fit = min(w/1280, h/720): the layout always has at least 1280x720 units.
- On a normal start the update check runs in the background and shows on the Home page. With `--launch` it is a page of its own.
- With `--launch` the window appears only after 0.4 s, or at once when there is something to decide.
- Reduced motion: M (controller: View) or the footer hint; remembered; also on when Windows' animation setting is off, and always without a GPU.
- A renderer that crashed at the last start is not tried again: that start uses software drawing.
