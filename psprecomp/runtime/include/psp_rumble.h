// Controller vibration (10 Dec). Generic: a game module asks for a rumble, the event loop (the SDL thread) plays it on player 1's
// controller (SDL_GameControllerRumble); when that controller cannot rumble, Android falls back to the device's own vibrator
// (SDL haptic). Strength follows Settings > Controls > Vibration (Off / Low / Medium / High, saved as "vibration").
#pragma once

// Any thread. low / high: the low- and high-frequency motors, 0..1 (scaled by the setting). ms: how long. A rumble asked for while
// another plays replaces it when it is at least as strong, else is dropped (a stream of small hits does not cut a KO short).
void psp_rumble(float low, float high, int ms);
// A pattern: up to 8 steps played one after another (a step with low = high = 0 is a pause). Priority decides between patterns:
// one asked for while another plays replaces it when its priority is at least the playing one's, else it is dropped.
struct PspRumbleStep { float low, high; int ms; };
void psp_rumble_pattern(const PspRumbleStep* steps, int n, float priority);
int psp_rumble_level();            // 0 Off, 1 Low, 2 Medium, 3 High
void psp_rumble_set_level(int v);
void psp_rumble_pump();            // event loop: plays what was asked for
