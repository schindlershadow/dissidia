// psp_fg.h: frame generation as the rest of the runtime sees it. Modes, targets and state; psp_fg.cpp ties the host
// client, the pacing and the renderer together.
#pragma once
#include <string>
#include "psp_gl.h"

enum class FgMode { Off, Fill, X2, X3, X4 };
void psp_fg_set_mode(FgMode m);
FgMode psp_fg_mode();
enum class FgEngine { Mako, Lsfg };         // MAKO FG, or LSFG with the player's own Lossless Scaling
void psp_fg_set_engine(FgEngine e);         // the host is replaced at the next present
FgEngine psp_fg_engine();
// A lsfg-vk or MAKO Vulkan layer is loaded into the game: nothing may be generated on top of it (the next start disables
// lsfg-vk). False until the renderer is Vulkan; asked once then, layers load with the instance. Render thread.
bool psp_fg_other_generator();
void psp_fg_set_target(int fps);            // what the player chose (Unlocked: the display's refresh rate)
void psp_fg_allow(bool fight);              // game module, any thread
int  psp_fg_real_cap(int target);           // fps the game should draw at; `target` when nothing is capped
/// Can it be turned on here? *why says why not. Any thread; off the main thread the main thread's last answer.
bool psp_fg_available(std::string* why);
bool psp_fg_present(GLuint fbo);            // render thread; true = everything for this frame was presented
struct FgStats { int real, shown, generated; bool active; };
FgStats psp_fg_stats();
// Render thread: something else is about to be shown (menu, liveness present): queued frames are dropped at once.
void psp_fg_interrupt();
void psp_fg_note_rollback();                // any thread: a re-simulation ran; no blending across it
void psp_fg_shutdown();                     // render thread: host, images and presenter go
