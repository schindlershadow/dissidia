// Host test for roster.cpp's gear= (what an added character can wear): fake guest RAM, fake originals. tests/run_gear_test.sh
#include "../runtime/roster.cpp"
#include <map>
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static std::vector<uint8_t> g_ram(0x08000000u);
static std::map<uint32_t, FuncPtr> g_hooks;
thread_local uint32_t g_func_ring[32];
thread_local uint32_t g_func_ring_pos;
void psp_dump_func_ring(const char*) {}
std::string dissidia_mods_dir() { return "/nonexistent"; }
std::string psp_path_to_host(const char* p) { return p; }
uint32_t psp_hle_stub_addr_for_nid(uint32_t) { return 0; }
void psp_dispatch_register(uint32_t a, FuncPtr f) { g_hooks[a] = f; }
uint32_t psp_kmem_bump_alloc_named(uint32_t, const char*) { return 0; }
uint8_t* R(uint32_t a) { return g_ram.data() + (a & 0x07FFFFFFu); }
void W32(uint32_t a, uint32_t v) { std::memcpy(R(a), &v, 4); }
uint32_t R32(uint32_t a) { uint32_t v; std::memcpy(&v, R(a), 4); return v; }

constexpr uint32_t HEAD = 0x09210000u, WANT = 0x09220000u, PAIR = 0x09220100u, MENU = 0x09220200u, PAGE = 0x09221000u;
uint32_t item(int i) { return HEAD + 16u + 104u * i; }
static uint32_t g_made_adds = 0, g_made_takes = 0;             // the parts of a made item
static std::vector<int> g_found;
void nothing(uint8_t*, recomp_context*) {}
void orig_who(uint8_t*, recomp_context* c) { c->r[2] = static_cast<int32_t>((R32(R32(c->r[4]) + 24u) & ~g_made_takes) | g_made_adds); }
void orig_may(uint8_t* m, recomp_context* c) { const uint32_t id = c->r[5]; orig_who(m, c); c->r[2] = (static_cast<uint32_t>(c->r[2]) >> ((id - 1u) & 31u)) & 1u; }
void orig_me(uint8_t*, recomp_context* c) { c->r[2] = static_cast<int32_t>(1u << ((R32(PAGE) - 1u) & 31u)); }
void orig_find(uint8_t*, recomp_context* c) {
    g_found.clear();
    for (uint32_t i = 0; i < R32(HEAD + 8u); i++) if (R32(item(i) + 24u) >> ((R32(c->r[6]) - 1u) & 31u) & 1u) g_found.push_back(static_cast<int>(i));
    c->r[2] = static_cast<int32_t>(g_found.size());
}
FuncPtr dissidia_ovl_menu_lookup(uint32_t a) { return a == 0x08AF3B64u ? orig_me : nullptr; }
FuncPtr psp_dispatch_probe_lookup(uint32_t a) { return a == 0x088C1234u ? orig_find : a == 0x088C1998u ? orig_who : a == 0x088C1AE8u ? orig_may : nothing; }

int32_t call(uint32_t f, uint32_t a0 = 0, uint32_t a1 = 0, uint32_t a2 = 0) {
    recomp_context c{};
    c.r[4] = static_cast<int32_t>(a0); c.r[5] = static_cast<int32_t>(a1); c.r[6] = static_cast<int32_t>(a2);
    g_hooks.at(f)(g_ram.data(), &c);
    return c.r[2];
}
bool may(int i, uint32_t id) { W32(PAIR, item(i)); return call(0x088C1AE8u, PAIR, id) != 0; }
bool menu(int i) { W32(PAIR, item(i)); return (static_cast<uint32_t>(call(0x088C1998u, PAIR)) & static_cast<uint32_t>(call(0x08AF3B64u, MENU))) != 0; }     // as FUN_08AF8F84 asks

int main() {
    // 35 like Bartz (9), swords and shields; 36 without gear=; a bad list is ignored
    setenv("PSPRECOMP_ROSTER", "35 nct200 9 nm=Noctis gear=0,12;36 viv100 9 gear=0,23", 1);
    dissidia_roster_init(g_ram.data());
    dissidia_roster_grid_install();
    for (uint32_t f : {0x088C1234u, 0x088C1998u, 0x088C1AE8u, 0x08AF3B64u}) CHECK(g_hooks.count(f));
    // a sword all but Firion wear, an axe Firion and Bartz wear, Firion's own, a shield everyone wears whatever its kind (a helmet's)
    const struct { uint8_t kind; uint32_t who; } T[] = {{0, 0xFFBFFFFBu}, {5, 0x104u}, {23, 4u}, {17, 0xFFBFFFFFu}};
    W32(ITEMS_HEAD, HEAD); W32(HEAD + 8u, 4);
    for (int i = 0; i < 4; i++) { R(item(i))[13] = T[i].kind; W32(item(i) + 24u, T[i].who); }
    const bool his[] = {true, false, false, true};
    W32(OVL_BASE, 2); W32(0x08B01CF8u, MENU); W32(MENU + 320u, PAGE);
    for (uint32_t id : {35u, 3u}) {
        W32(PAGE, id);
        for (int i = 0; i < 4; i++) {
            const bool want = id == 35u ? his[i] : (T[i].who & 4u) != 0;
            CHECK(menu(i) == want);
            CHECK(may(i, id) == want);
        }
    }
    CHECK(!may(2, 36) && may(0, 36));                             // no gear= (a bad one): as the game has it
    // a made item: its parts let Bartz wear an axe no longer, or a sword-like of his own
    W32(PAGE, 35);
    g_made_takes = 0x100u; CHECK(!menu(0) && !may(0, 35)); g_made_takes = 0;
    g_made_adds = 0x100u; CHECK(menu(2) && may(2, 35)); g_made_adds = 0;
    // the computer's
    W32(WANT, 35); CHECK(call(0x088C1234u, 0, 64, WANT) == 2 && g_found == (std::vector<int>{0, 3}));
    CHECK(R32(WANT) == 35u); for (int i = 0; i < 4; i++) CHECK(R32(item(i) + 24u) == T[i].who);
    W32(WANT, 3); CHECK(call(0x088C1234u, 0, 64, WANT) == 3);
    std::puts("ok test_gear");
}
