// pad_repeat.h: two copies in lock step go on after any dropout, whatever input delay each has. (run_pad_repeat_test.sh)
#include "pad_repeat.h"
#include <cstdio>
#include <set>
#include <vector>

struct Copy {
    uint32_t frame = 0, delay, newest;
    std::set<uint32_t> mine, theirs;
    explicit Copy(uint32_t d) : delay(d), newest(d) { for (uint32_t f = 0; f <= d; f++) mine.insert(f); }
    std::vector<uint32_t> packet() const {
        std::vector<uint32_t> v;
        for (uint32_t i = 0, n = pad_repeat_lockstep(newest, *mine.begin()); i < n; i++) v.push_back(newest - i);
        return v;
    }
    bool step() {      // as comm_battle.cpp: play the frame once the other's pad is here, keep 8 played ones
        if (!theirs.count(frame)) return false;
        mine.erase(mine.begin(), mine.lower_bound(frame > PAD_HISTORY ? frame - PAD_HISTORY : 0));
        frame++; newest = frame + delay; mine.insert(newest);
        return true;
    }
};

int main() {
    int bad = 0;
    for (uint32_t da = 1; da <= 8; da++) for (uint32_t db = 1; db <= 8; db++) for (int from = 20; from < 60; from++) for (int side = 0; side < 3; side++) {
        Copy a(da), b(db);
        for (int t = 0; t < 400; t++) {
            const bool cut = t >= from && t < from + 40;      // nothing arrives (from A, from B, both)
            const auto pa = a.packet(), pb = b.packet();
            if (!(cut && side != 1)) b.theirs.insert(pa.begin(), pa.end());
            if (!(cut && side != 0)) a.theirs.insert(pb.begin(), pb.end());
            a.step(); b.step();
            if (t % 3 == 0) a.step();                        // one copy is faster
        }
        if (a.frame < 300 || b.frame < 300) { if (!bad++) std::printf("FAIL delays %u/%u, dropout at %d of side %d: stuck at %u and %u\n", da, db, from, side, a.frame, b.frame); }
    }
    std::printf(bad ? "%d stuck\n" : "pad repeat: ok\n", bad);
    return bad != 0;
}
