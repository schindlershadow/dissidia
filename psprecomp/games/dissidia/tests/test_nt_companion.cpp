// Host test for nt_companion.cpp (roster.txt companion=): fake guest RAM, fake originals, twelve fighters with a companion each.
// No runtime build, no game run: tools/test_nt_companion.py builds and runs it.
#include "../runtime/nt_companion.cpp"
#include <cstdlib>
#include <map>
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static std::vector<uint8_t> g_mem(0x08000000u);
static uint8_t g_lines[PSP_WMAP_PG + (PSP_MAP_SIZE >> 12)];
__thread uint8_t* psp_wmap __attribute__((tls_model("initial-exec"))) = g_lines;
static std::map<uint32_t, FuncPtr> g_hooks;
void psp_dispatch_register(uint32_t a, FuncPtr f) { g_hooks[a] = f; }
FuncPtr psp_dispatch_probe_lookup(uint32_t a) { const auto i = g_hooks.find(a); return i == g_hooks.end() ? nullptr : i->second; }
FuncPtr dissidia_ovl_battle_lookup(uint32_t a) { return psp_dispatch_probe_lookup(a); }
bool dissidia_tagteam_off_stage(uint32_t a) { return std::fabs(rd<float>(g_mem.data(), a + 0x80u)) >= 1000.f; }

constexpr uint32_t ROWS = 0x09100000u, FIGHTERS = 0x09200000u, OBJECTS = 0x09400000u, PLYA = 0x09600000u, HOLDER = 0x09610000u;
constexpr int CALL = 84, LAND = 85, WAITS = 86, RUSH = 87, STRIKE = 88, FLIGHT = 89, ARRIVED = 90, CARRIED = 91, LEAVE = 92, YUNAS = 3, ACTION = 3100;
uint8_t* const M = g_mem.data();
uint32_t fighter(int i) { return FIGHTERS + 0x2000u * i; }
uint32_t list(int i) { return fighter(i) + 0xD64u; }
static int g_objects = 0;
static float g_dt = 2.f;
static uint32_t g_started = 0;
static float g_way[3], g_turned = 0.f;

void play(uint32_t obj) { wr(M, obj + ACT_MOTION_T, 0.f); wr<uint32_t>(M, obj + ACT_FLAGS, 0); }
void find(uint8_t*, recomp_context* c) { c->r[2] = ROWS + ROW * c->r[4]; }
void step(uint8_t*, recomp_context* c) { c->f[0] = g_dt; }
void next_row(uint8_t*, recomp_context* c) {
    const uint32_t row = ROWS + ROW * c->r[5];
    wr(M, c->r[4] + E_ROW, row);
    if (rd<uint16_t>(M, row + 6u) & 0x20u) wr<uint8_t>(M, c->r[4] + E_GO, 0);
    play(rd<uint32_t>(M, c->r[4] + E_OBJ)); wr<int16_t>(M, c->r[4] + E_STATE, 1);
}
void spawn(uint8_t*, recomp_context* c) {
    c->r[2] = 0;
    for (uint32_t e = c->r[4]; e < c->r[4] + 0x200u; e += 0x20u)
        if (!rd<int16_t>(M, e + E_STATE)) {
            const uint32_t obj = OBJECTS + 0x800u * (g_objects++ % 200);
            wr(M, e + E_OBJ, obj); wr<int16_t>(M, e + E_ID, c->r[6]); wr<uint8_t>(M, e + E_GO, 1);
            wr(M, obj + O_OWNER, uint32_t(c->r[4] - 0xD64u));
            recomp_context n = *c; n.r[4] = e; next_row(M, &n);
            c->r[2] = e; return;
        }
}
void vanish(uint8_t*, recomp_context* c) { CHECK(c->r[5] == 1); wr<int16_t>(M, c->r[4] + E_STATE, 2); }
void entry_tick(uint8_t*, recomp_context* c) { if (M[psp_off(c->r[4] + E_GO)] || rd<int16_t>(M, c->r[4] + E_STATE) == 2) wr<int16_t>(M, c->r[4] + E_STATE, 0); }
static float g_floor = 0.f;
void add_speed(uint8_t*, recomp_context* c) { for (int i = 0; i < 3; i++) g_way[i] = rd<float>(M, c->r[5] + 4u * i); }
void turn_to(uint8_t*, recomp_context* c) { CHECK(c->r[5] == 0x09690000); g_turned = c->f[12]; }
static int g_landed = 0;
void land(uint8_t*, recomp_context*) { g_landed++; }
static float g_base = 0.f, g_offset = 0.f;
void place(uint8_t*, recomp_context* c) { const uint32_t o = rd<uint32_t>(M, c->r[5] + O_OWNER); g_base = rd<float>(M, o + 0x34u); g_offset = rd<float>(M, c->r[5] + O_LOCAL_Y); }
void world(uint8_t*, recomp_context* c) { c->r[2] = 0x09700000; }
void floor_below(uint8_t*, recomp_context* c) { c->f[0] = rd<float>(M, c->r[6] + 4u) >= g_floor ? g_floor : -100.f; }
void select(uint8_t*, recomp_context* c) { c->r[2] = 0; }
void start(uint8_t*, recomp_context* c) {     // the game's own gates on +0x198
    const uint8_t gate = M[psp_off(c->r[4] + ACT_GATE)]; recomp_context n = *c; n.r[5] = c->r[4]; g_hooks.at(PLYA_SELECT)(M, &n); 
    if (gate & 0x40u ? n.r[2] == c->r[6] : (gate & 0x80u) && n.r[2] != c->r[6]) n.r[2] = 0;
    g_started = n.r[2] ? rd<uint16_t>(M, n.r[2]) : 0; c->r[2] = n.r[2] != 0;
}

void frame(int i, float motion = 20.f) {      // one tick of fighter i's objects; every motion is `motion` ticks long
    for (uint32_t e = list(i); e < list(i) + 0x200u; e += 0x20u) {
        if (!rd<int16_t>(M, e + E_STATE)) continue;
        const uint32_t obj = rd<uint32_t>(M, e + E_OBJ);
        const float t = rd<float>(M, obj + ACT_MOTION_T) + g_dt;
        wr(M, obj + ACT_MOTION_T, t); if (t >= motion) wr<uint32_t>(M, obj + ACT_FLAGS, 1);
        recomp_context c{}; c.r[4] = e; c.r[29] = 0x09680000; g_hooks.at(ENTRY_TICK)(M, &c);
    }
}
uint32_t calls(int i, int row) { recomp_context c{}; c.r[4] = list(i); c.r[5] = row; c.r[6] = 55; g_hooks.at(SPAWN)(M, &c); return c.r[2]; }
std::vector<int> out(int i) { std::vector<int> v; for (uint32_t e = list(i); e < list(i) + 0x200u; e += 0x20u) if (rd<int16_t>(M, e + E_STATE)) v.push_back(rd<int32_t>(M, rd<uint32_t>(M, e + E_ROW))); return v; }
using V = std::vector<int>;
int wait_ticks(int i) { int n = 0; while (out(i) == V{WAITS} && n < 5000) { frame(i); n++; } return n; }
void to_wait(int i) { calls(i, CALL); calls(i, CALL); for (int k = 0; k < 40 && out(i) != V{WAITS}; k++) frame(i); CHECK(out(i) == V{WAITS}); }

int main() {
    CHECK(!dissidia_nt_companion_token("86") && !dissidia_nt_companion_token("86,0,5"));
    dissidia_nt_companion_install(); CHECK(g_hooks.empty());                       // nobody has one: no hook
    CHECK(dissidia_nt_companion_token("86,20,3100"));
    g_hooks = {{ENTRY_TICK, entry_tick}, {SPAWN, spawn}, {NEXT_ROW, next_row}, {FIND_ROW, find}, {STEP, step}, {PLYA_SELECT, select}, {START_ACTION, start}, {STAGE_WORLD, world}, {STAGE_FLOOR, floor_below}, {ADD_SPEED, add_speed}, {TURN_TO, turn_to}, {PLACE, place}, {VANISH, vanish}, {HIT_LAND, land}};
    dissidia_nt_companion_install();
    g_hooks[PLYA_SELECT] = select;                                                 // another hook that came later and never asks hers (roster.cpp, dissidia_test_action)
    for (int k = 0; k <= LEAVE; k++) {
        const uint32_t w = ROWS + ROW * k; const bool hers = k >= CALL;
        wr<int32_t>(M, w, k); M[psp_off(w + R_CHAR)] = hers ? 41 : 28; wr<uint16_t>(M, w + 6u, hers ? 0x120 : 0x100); wr<uint16_t>(M, w + R_OBJECT, hers ? 900 : 655);
        wr<int16_t>(M, w + R_NEXT, k == CALL || k == LAND ? 1 : hers ? 0 : -1); wr<int16_t>(M, w + R_TICKS, k == RUSH ? 30 : hers ? 0 : -1); wr<int16_t>(M, w + R_HOW, k == RUSH ? FROM_WAIT : hers ? 0 : -1);
    }
    { const uint32_t w = ROWS + ROW * FLIGHT; wr<int16_t>(M, w + R_NEXT, 1); wr<int16_t>(M, w + R_TICKS, 40); wr<int16_t>(M, w + R_HOW, IN_THE_AIR | FLIES); wr<int16_t>(M, w + R_TURN, 50); wr<int16_t>(M, w + R_STEEP, 30); wr<int16_t>(M, w + R_STOP, 50); wr<int16_t>(M, w + R_AIM, 10); }
    wr<int16_t>(M, ROWS + ROW * CARRIED + R_HOW, IN_THE_AIR | HELD); wr<int16_t>(M, ROWS + ROW * LEAVE + R_HOW, GO);
    wr<uint32_t>(M, OVL_BASE, 1); wr<uint32_t>(M, PLYA_HOLDER, HOLDER); wr<uint32_t>(M, PLYA + 0x88u, PLYA + 0x100u); wr<uint32_t>(M, PLYA + 0x104u, 2);
    wr<uint16_t>(M, PLYA + 0x108u, ACTION); wr<uint16_t>(M, PLYA + 0x108u + 0x74u, ACTION + 1);
    for (int i = 0; i < 12; i++) { const uint32_t st = 0x09620000u + 0x100u * i; wr(M, fighter(i) + ACT_STATUS, st); wr<int32_t>(M, st + 0xCu, 5000); wr(M, fighter(i) + ACT_MOVESET, PLYA); }

    for (int i = 0; i < 12; i++) to_wait(i);                                       // twelve at a time, each her own
    for (int k = 0; k < 100; k++) frame(3);
    for (int i = 0; i < 12; i++) { const int n = wait_ticks(i); CHECK(std::abs(n + (i == 3 ? 100 : 0) - 600) <= 1); CHECK(out(i).empty()); }     // 20 s of ticks of 2

    to_wait(0); CHECK(rd<int16_t>(M, list(0) + E_ID) != 55);                       // her caller's event does not find her and start her again
    g_dt = 0.f; for (int k = 0; k < 3000; k++) frame(0);               // a pause
    CHECK(out(0) == V{WAITS}); g_dt = 2.f; CHECK(std::abs(wait_ticks(0) - 600) <= 1);
    to_wait(0); for (int k = 0; k < 50; k++) frame(0);                             // a rollback: guest memory alone brings it back
    { const std::vector<uint8_t> was(g_mem.begin() + 0x01000000, g_mem.begin() + 0x01700000); const int n = wait_ticks(0); std::copy(was.begin(), was.end(), g_mem.begin() + 0x01000000); CHECK(wait_ticks(0) == n); }

    to_wait(0); const uint32_t at = rd<uint32_t>(M, list(0) + E_OBJ);              // Rush: from where she waits, then she is gone
    calls(0, RUSH); calls(0, RUSH); CHECK(out(0) == V{RUSH} && rd<uint32_t>(M, list(0) + E_OBJ) == at);
    for (int k = 0; k < 14; k++) frame(0, 10.f);
    CHECK(out(0) == V{RUSH}); for (int k = 0; k < 3; k++) frame(0, 10.f);          // (30 ticks, though her clip ended after 10)
    CHECK(out(0).empty());
    calls(0, RUSH); CHECK(out(0) == V{RUSH}); for (int k = 0; k < 20; k++) frame(0);      // nobody waits: from her owner
    to_wait(0); CHECK(calls(0, STRIKE) != 0); frame(0); CHECK(out(0) == V{STRIKE}); for (int k = 0; k < 20; k++) frame(0);     // another attack of hers: never two
    to_wait(0); calls(0, CALL); CHECK(rd<int16_t>(M, list(0) + E_STATE) == 2);      // not seen for one more frame
    frame(0); CHECK(out(0) == V{CALL}); for (int k = 0; k < 40; k++) frame(0);
    wr<int32_t>(M, rd<uint32_t>(M, fighter(0) + ACT_STATUS) + 8u, 5000); frame(0); CHECK(out(0).empty());                     // KO
    wr<int32_t>(M, rd<uint32_t>(M, fighter(0) + ACT_STATUS) + 8u, 0);
    to_wait(0); wr(M, fighter(0) + 0x80u, 5000.f); frame(0); CHECK(out(0).empty()); wr(M, fighter(0) + 0x80u, 0.f);            // tagged out
    to_wait(0); M[psp_off(fighter(0) + ACT_FORM)] = 1; frame(0); CHECK(out(0).empty()); M[psp_off(fighter(0) + ACT_FORM)] = 0;   // Angel Wing

    const auto hold = [](bool on) { wr<uint32_t>(M, fighter(0) + ACT_INPUT, on ? CIRCLE_HELD : 0); };
    wr<int16_t>(M, fighter(0) + ACT_SCRIPT, 10050); hold(true); to_wait(0);
    for (int k = 0; k < 30; k++) frame(0);
    CHECK(!g_started);                                                             // still the press that called her
    hold(false); frame(0); hold(true); for (int k = 0; k < 5; k++) frame(0);
    CHECK(!g_started); frame(0); CHECK(g_started == ACTION);
    g_started = 0; for (int k = 0; k < 30; k++) frame(0);
    CHECK(!g_started);                                                             // once a press
    hold(false); frame(0); hold(true); wr(M, fighter(0) + ACT_Y, 3.f); for (int k = 0; k < 6; k++) frame(0);
    CHECK(g_started == ACTION + 1); g_started = 0;
    hold(false); frame(0); hold(true); wr(M, fighter(0) + ACT_FLOOR, 3.f); for (int k = 0; k < 6; k++) frame(0);
    CHECK(g_started == ACTION); g_started = 0;                                     // on high ground he is not in the air
    for (const int gate : {0x40, 0x80}) {                                          // in the middle of an attack, whatever it lets through
        M[psp_off(fighter(0) + ACT_GATE)] = static_cast<uint8_t>(gate); hold(false); frame(0); hold(true); for (int k = 0; k < 6; k++) frame(0);
        CHECK(g_started == ACTION); g_started = 0;
    }
    hold(false); frame(0); hold(true); wr<uint32_t>(M, fighter(0) + ACT_STATE, HP_ATTACK); for (int k = 0; k < 30; k++) frame(0);
    CHECK(!g_started); hold(false);                                                // no cancel out of an HP attack
    { recomp_context c{}; c.r[5] = fighter(0); g_hooks.at(PLYA_SELECT)(M, &c); CHECK(c.r[2] == 0 && g_hooks.at(PLYA_SELECT) == static_cast<FuncPtr>(select)); }

    const auto y = [] { return rd<float>(M, rd<uint32_t>(M, list(2) + E_OBJ) + ACT_Y); };
    const auto lift = [](float v) { wr(M, rd<uint32_t>(M, list(2) + E_OBJ) + ACT_Y, v); };
    calls(2, CALL); frame(2); lift(3.f); for (int k = 0; k < 12; k++) frame(2);      // her clip has ended, she still falls
    CHECK(out(2) == V{CALL} && y() > 0.f); for (int k = 0; k < 10; k++) frame(2);
    CHECK(out(2) == V{LAND} && y() == 0.f); for (int k = 0; k < 12; k++) frame(2);
    g_floor = 0.5f; for (int k = 0; k < 4; k++) frame(2);
    CHECK(out(2) == V{WAITS} && y() == 0.5f);                                      // up a step
    lift(-5.f); frame(2); CHECK(y() == -5.f); g_floor = 0.f; lift(0.f);            // nothing under her: she stays there
    wr<int16_t>(M, ROWS + ROW * STRIKE + R_HOW, IN_THE_AIR); calls(2, STRIKE); frame(2); frame(2); lift(1.8f); for (int k = 0; k < 4; k++) frame(2);
    CHECK(out(2) == V{STRIKE} && y() == 1.8f); for (int k = 0; k < 10; k++) frame(2);
    CHECK(out(2).empty());

    constexpr uint32_t FOE = 0x09690000u, WAY = 0x09698000u;
    const auto fly = [&](uint32_t actor) { const float ahead[3] = {0.f, 0.f, 1.f}; for (uint32_t i = 0; i < 3; i++) wr(M, WAY + 4u * i, ahead[i]); g_turned = 0.f;
        recomp_context c{}; c.r[4] = actor; c.r[5] = WAY; c.r[29] = 0x09680000; c.f[12] = 1.4f; g_hooks.at(ADD_SPEED)(M, &c); CHECK(c.f[12] == 1.4f); };
    const auto pitch = [] { return std::atan2(g_way[1], g_way[2]) / RAD; };
    wr(M, fighter(4) + ACT_FOE, FOE); wr(M, FOE + ACT_Z, 20.f);
    const auto live = [] { uint32_t e = list(4); while (e < list(4) + 0x1E0u && (!rd<int16_t>(M, e + E_STATE) || M[psp_off(e + E_GO)])) e += E_SIZE; return e; };
    to_wait(4); calls(4, FLIGHT); frame(4); CHECK(out(4) == V{FLIGHT});              // Cannon, Strike, Rush: NT's projectile, where the dog is
    const uint32_t dog = rd<uint32_t>(M, live() + E_OBJ); wr<uint8_t>(M, dog + ACT_KIND, 3);
    fly(dog); CHECK(std::fabs(pitch() - std::atan2(1.f, 20.f) / RAD) < .01f && !g_turned);      // at the foe's middle
    wr(M, FOE + ACT_Y, 50.f); fly(dog); CHECK(std::fabs(pitch() - 30.f) < .01f);     // not steeper than she may
    wr(M, FOE + ACT_Y, -1.f); frame(4); frame(4); fly(dog); CHECK(std::fabs(pitch() - 29.f) < .01f && std::fabs(g_turned - RAD) < 1e-5f);     // after that no more than the turn: half a degree a tick
    wr(M, FOE + ACT_Z, 4.f); fly(dog); CHECK(std::fabs(pitch() - 29.f) < .01f && !g_turned);    // near him straight on
    fly(fighter(4)); CHECK(g_way[1] == 0.f); wr(M, FOE + ACT_Y, 0.f);                // anybody else's speed stays as it is
    { constexpr uint32_t HIT = 0x096A0000u; recomp_context c{}; c.r[5] = HIT; wr(M, HIT + HIT_BY, fighter(4)); g_hooks.at(HIT_LAND)(M, &c); frame(4); CHECK(out(4) == V{FLIGHT} && g_landed == 1);      // her owner's blow does not
      wr(M, HIT + HIT_BY, dog); g_hooks.at(HIT_LAND)(M, &c); CHECK(g_landed == 2); }
    frame(4); CHECK(out(4) == V{ARRIVED} && !(rd<uint32_t>(M, dog + ACT_STATE) & HAS_HIT));       // her hit ends it
    fly(dog); CHECK(g_way[1] == 0.f); for (int k = 0; k < 20; k++) frame(4);
    CHECK(out(4).empty()); calls(4, FLIGHT); for (int k = 0; k < 19; k++) frame(4);
    CHECK(out(4) == V{FLIGHT}); frame(4); CHECK(out(4) == V{ARRIVED});               // or its 40 ticks
    for (int k = 0; k < 20; k++) frame(4);
    to_wait(4); CHECK(!calls(4, LEAVE)); frame(4); CHECK(out(4).empty());            // Wishing Star: who waits goes
    to_wait(4); CHECK(rd<int16_t>(M, calls(4, CARRIED) + E_ID) == 55); frame(4); CHECK(out(4) == V{CARRIED});      // held: 012 finds her by the event's number
    wr<uint8_t>(M, live() + E_GO, 0); for (int k = 0; k < 40; k++) frame(4);
    CHECK(out(4) == V{CARRIED}); { const uint32_t held = live(); wr<uint8_t>(M, held + E_GO, 1); calls(4, FLIGHT); CHECK(rd<int16_t>(M, held + E_STATE) == 2); } frame(4); CHECK(out(4) == V{FLIGHT});        // ... and lets her go; thrown she is the only one

    const auto placed = [&](uint32_t o) { recomp_context c{}; c.r[5] = o; g_hooks.at(PLACE)(M, &c); };
    wr(M, fighter(4) + 0x34u, 2.f); wr<int16_t>(M, dog + O_BONE, 0x4000); wr(M, dog + O_LOCAL_Y, 1.8f);
    for (int k = 0; k < 40; k++) frame(4);
    calls(4, FLIGHT); const uint32_t thrown = rd<uint32_t>(M, live() + E_OBJ);
    wr<uint8_t>(M, thrown + ACT_KIND, 3); wr<int16_t>(M, thrown + O_BONE, 0x4000); wr(M, thrown + O_LOCAL_Y, 1.8f); placed(thrown);
    CHECK(std::fabs(g_base - 3.f) < 1e-5f && std::fabs(g_offset - .8f) < 1e-5f && rd<float>(M, fighter(4) + 0x34u) == 2.f && rd<float>(M, thrown + O_LOCAL_Y) == 1.8f);      // from her owner's chest: the sweep from his feet ends in the floor
    wr<int16_t>(M, thrown + O_BONE, 2); placed(thrown); CHECK(g_base == 2.f && g_offset == 1.8f);      // on a bone: as it is
    calls(1, YUNAS); CHECK(out(1) == V{YUNAS} && rd<int16_t>(M, list(1) + E_ID) == 55); calls(1, YUNAS); CHECK(out(1).size() == 2); wr(M, list(1) + E_LEFT, 7.f); frame(1); CHECK(rd<float>(M, list(1) + E_LEFT) == 7.f);   // Yuna's aeons: the game's own way
    { recomp_context c{}; CHECK(dissidia_nt_companion_row(M, &c, CARRIED) && !dissidia_nt_companion_row(M, &c, YUNAS));
      to_wait(5); const uint32_t obj = rd<uint32_t>(M, calls(5, CARRIED) + E_OBJ); frame(5); wr<uint8_t>(M, obj + ACT_KIND, 3);
      CHECK(out(5) == V{CARRIED} && !dissidia_nt_companion_intro(M, &c, obj));       // in a fight she stands still with everybody
      wr<int16_t>(M, fighter(5) + ACT_SCRIPT, 1100); CHECK(dissidia_nt_companion_intro(M, &c, obj) == fighter(5) && !dissidia_nt_companion_intro(M, &c, fighter(5))); }
    std::printf("nt_companion: ok\n");
}
