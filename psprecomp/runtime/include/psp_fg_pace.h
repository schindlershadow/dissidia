// psp_fg_pace.h: which frames frame generation shows, and when. Pure arithmetic (no platform, no GL); times in ms.
// While FgNeed is off the caller does not use FgPace at all: real frames go out at once, without added delay.
#pragma once

struct FgShow { enum Kind { Gen, Cur } kind; float t; double due_ms; };   // t: between the previous real frame (0) and this one (1)

class FgPace {
public:
    void reset();
    // A new real frame; writes the frames to show into out, ending with Cur, and returns how many.
    // fixed_n = 0: fill up to one per period_ms; 2..4: fixed multiple.
    // lead_ms: how long after the real frame the first generated one can be due at the earliest (the host's time). Where
    // the schedule gives less, it is shifted later, slowly and steadily; the shift outlives reset().
    int push(double t_ms, double period_ms, int fixed_n, FgShow* out, int max, double lead_ms = 0);

private:
    int n_ = -1;           // intervals since the last reset; -1: no frame yet
    double prev_ = 0;      // the last real frame
    double smooth_ = 0;    // smoothed real interval
    double period_ = 0;    // fill: the period the anchor counts in
    double anchor_ = 0;    // fill: frames shown since this time follow the clock
    double shown_ = 0;
    double clock_ = 0;     // fill: due time of the last show
    bool clocked_ = false;
    double shift_ = 0;     // added to the schedule, for the first generated slot's lead
    double low_[2] = {1e9, 1e9};   // the smallest lead of this and the last window
    double window_ = 0;    // when this window began
    void steer(double t_ms, double lead, double want);
};

// How long the host takes from a real frame's arrival to its first generated frame: a running 95th percentile.
class FgHostTime {
public:
    // What one real frame showed: it was finished ms after the arrival (Took), by then at the latest (Within: it was
    // already there when looked at), or not yet (Over).
    enum Seen { Took, Within, Over };
    void add(double ms, Seen seen);
    // The first generated frame of a real frame, times in ms after its arrival: looked at at look_ms (there: finished by
    // then; past: already past its due time), the wait, if any, over at done_ms (done: finished), due at due_ms.
    void first(bool there, bool done, bool past, double look_ms, double done_ms, double due_ms) {
        if (past) add(look_ms, Over);   // ready or not, it was too late: the lead has to grow
        else if (there) add(look_ms, Within);
        else if (done) add(done_ms, Took);
        else add(due_ms, Over);
    }
    double lead() const { return est_ > 0 ? est_ + 1 : 0; }   // with 1 ms of margin, for FgPace::push

private:
    double est_ = 0;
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
