// psp_fg_pace.h: which frames frame generation shows, and when. Pure arithmetic (no platform, no GL); times in ms.
// While FgNeed is off the caller does not use FgPace at all: real frames go out at once, without added delay.
#pragma once

struct FgShow { enum Kind { Gen, Cur } kind; float t; double due_ms; };   // t: between the previous real frame (0) and this one (1)

class FgPace {
public:
    void reset();
    // A new real frame; writes the frames to show into out, ending with Cur, and returns how many.
    // fixed_n = 0: fill up to one per period_ms; 2..4: fixed multiple.
    int push(double t_ms, double period_ms, int fixed_n, FgShow* out, int max);

private:
    int n_ = -1;           // intervals since the last reset; -1: no frame yet
    double prev_ = 0;      // the last real frame
    double smooth_ = 0;    // smoothed real interval
    double period_ = 0;    // fill: the period the anchor counts in
    double anchor_ = 0;    // fill: frames shown since this time follow the clock
    double shown_ = 0;
    double clock_ = 0;     // fill: due time of the last show
    bool clocked_ = false;
};

class FgNeed {   // fill mode: is generation needed?
public:
    void reset();
    bool update(double real_fps, double target_fps, double now_ms);

private:
    bool on_ = false;
    double since_ = -1;   // off: since when the rate is low; on: the start of the 3 s window; -1: neither
    double sum_ = 0;      // on: the rates of the window
    int count_ = 0;
};
