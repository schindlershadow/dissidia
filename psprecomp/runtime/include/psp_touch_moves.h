// When a touch move button (dodge, dash, assists, EX) shows: psp_touch.cpp, tests/test_touch_moves.cpp.
#pragma once
#include <algorithm>

struct MoveFade {
    float blocked = 0;    // seconds since the move could last be used
    float alpha = 0;      // 0..1, drawing
    bool live = false;    // takes new touches
};

// fight: a fight is on; usable: the move can be used now; held: a finger is on the button (it then stays);
// grace: how long (s) a blocked move keeps its button; dt: seconds since the last step.
inline void move_fade_step(MoveFade& f, bool fight, bool usable, bool held, float grace, float dt) {
    f.blocked = usable ? 0.0f : f.blocked + dt;
    f.live = (fight && (usable || (f.live && f.blocked <= grace))) || (held && f.live);
    const float step = dt / 0.12f;
    f.alpha = std::clamp(f.alpha + (f.live ? step : -step), 0.0f, 1.0f);
}
