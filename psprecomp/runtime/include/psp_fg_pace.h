// psp_fg_pace.h: which frames frame generation shows, and when. Pure arithmetic (no platform, no GL); times in ms.
#pragma once

struct FgShow { enum Kind { Prev, Gen, Cur } kind; float t; double due_ms; };

class FgPace {
public:
    void reset();
    // A new real frame at t_ms; writes the frames to show in (previous, this] into out and returns how many.
    // Prev and Cur are the real frames (t 0 and 1); Gen is at t between them.
    int push(double t_ms, double period_ms, FgShow* out, int max);

private:
    int n_ = -1;          // intervals since the last reset; -1: no frame yet
    double prev_ = 0;     // the last real frame
    double smooth_ = 0;   // smoothed real interval
    double next_ = 0;     // the next grid time
};

class FgNeed {   // fill mode: is generation needed?
public:
    void reset();
    bool update(double real_fps, double target_fps, double now_ms);

private:
    bool on_ = false;
    double since_ = -1;   // when the rate started asking for the other state; -1: it does not
};
