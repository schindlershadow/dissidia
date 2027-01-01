// Host test for nt_burst.cpp: right, wrong, late and early presses, what the wheel is told of each, and that a motion
// is waited for. Run with run_nt_burst_test.sh.
#include "../runtime/nt_burst.cpp"
#include <cstdlib>
#include <map>
#include <vector>

#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static std::vector<uint8_t> g_ram(0x08000000u);
static std::map<uint32_t, FuncPtr> g_hooks;
constexpr uint32_t ACTOR = 0x09210000u, OBJ = 0x09230000u, SPEC = 0x09231000u, SCRATCH_AT = 0x09232000u;
static uint32_t g_ways = 0, g_script = 0;          // held now: a bit a way; the script played last

template <class T> void put(uint32_t a, T v) { wr<T>(g_ram.data(), a, v); }
template <class T> T get(uint32_t a) { return rd<T>(g_ram.data(), a); }

void fake(uint8_t*, recomp_context* ctx) { ctx->r[2] = 0; }
template <int I> void pressed(uint8_t*, recomp_context* ctx) { ctx->r[2] = g_ways >> I & 1u; }
void play(uint8_t*, recomp_context* ctx) { g_script = static_cast<uint32_t>(ctx->r[5]); put<uint16_t>(ACTOR + ACT_SCRIPT, static_cast<uint16_t>(g_script)); put<uint32_t>(ACTOR + ACT_FLAGS, 0); }
FuncPtr dissidia_ovl_battle_lookup(uint32_t a) {
    return a == PRESSED[0] ? pressed<0> : a == PRESSED[1] ? pressed<1> : a == PRESSED[2] ? pressed<2> : a == PRESSED[3] ? pressed<3> : fake;
}
FuncPtr psp_dispatch_probe_lookup(uint32_t a) { return a == PLAY ? play : fake; }
void psp_dispatch_register(uint32_t a, FuncPtr f) { g_hooks[a] = f; }
bool dissidia_roster_ring_burst(const uint8_t*, uint32_t, int out[3]) { out[0] = 4; out[1] = 8; out[2] = 72; return true; }

const dissidia::CommandWheel& step(float t, uint32_t ways = 0, bool over = false) {      // one game frame: his motion at t, held ways, motion at its end
    put<float>(ACTOR + ACT_MOTION_TIME, t); put<uint32_t>(ACTOR + ACT_FLAGS, over ? 1u : 0u); g_ways = ways;
    recomp_context ctx{}; ctx.r[4] = static_cast<int32_t>(OBJ);
    g_hooks.at(ROUND)(g_ram.data(), &ctx);
    return g_view.w;
}
uint32_t strike(int way) { return WEAPONS_SCRIPT + 2u + 2u * static_cast<uint32_t>(way); }
void prompt_up() { step(0.f); step(2.f); step(4.f); }

int main() {
    put<uint32_t>(OVL_BASE, 1u); put<float>(TICK, 2.f); put<uint32_t>(DICE, 12345u);
    put(OBJ, ACTOR); put(OBJ + OBJ_SPEC, SPEC); put(OBJ + OBJ_SCRATCH, SCRATCH_AT);
    dissidia_nt_burst_install();
    step(0.f);                                     // the weapons come
    const dissidia::CommandWheel* w = &step(40.f, 0, true);
    CHECK(w->lit >= 0 && w->hit == 0 && w->miss == 0);

    const int a = w->lit;                          // round 0: a press before the window says nothing, the right one in it wins
    prompt_up(); w = &step(5.f, 1u << ((a + 1) & 3)); CHECK(!w->miss);
    w = &step(20.f, 1u << a);
    CHECK(w->hit == 1u << a && !w->miss && !w->wrong && w->lit == a && w->t < 0.f);
    step(40.f); CHECK(g_script != strike(a));      // not before his motion has ended
    step(74.f, 0, true); CHECK(g_script == strike(a));
    w = &step(90.f, 0, true);

    const int b = w->lit, bad = (b + 1) & 3;       // round 1: another way: that one is told too, no strike
    CHECK(b != a); prompt_up();
    w = &step(20.f, 1u << bad);
    CHECK(w->miss == 1u << b && w->wrong == 1u << bad && w->hit == 1u << a);
    w = &step(74.f, 0, true); CHECK(g_script != strike(b) && !w->wrong);

    const int c = w->lit;                          // round 2: too late, nothing was pressed
    prompt_up(); step(70.f); w = &step(73.f);
    CHECK(w->miss == (1u << b | 1u << c) && !w->wrong);
    w = &step(74.f, 0, true);

    const int d = w->lit;
    prompt_up(); step(20.f, 1u << d); step(74.f, 0, true); w = &step(90.f, 0, true);
    CHECK(w->end && w->hit == (1u << a | 1u << d) && g_script == NORMAL);
    std::puts("ok test_nt_burst");
}
