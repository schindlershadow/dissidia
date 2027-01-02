// Host test for roster.cpp: the ablt relocation, the extras' private save records and their sidecar files, driven
// against a fake guest RAM, fake originals and fake sceUtilitySavedata stubs (no runtime build, no game run, no game data).
//   tests/run_roster_hooks_test.sh
// roster.cpp is included so the test can reach its internal state.
#include "../runtime/roster.cpp"
#include <array>
#include <map>
#include <cstdlib>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static std::vector<uint8_t> g_ram(0x08000000u);
std::string dissidia_mods_dir() { return "/nonexistent"; }
static void strip_stub(uint8_t*, recomp_context*) {}
static FuncPtr g_show_stub = nullptr;   // the Assist page's name lines
static void show_stub(uint8_t* r, recomp_context* c) { g_show_stub(r, c); }
FuncPtr dissidia_ovl_menu_lookup(uint32_t a) { return a == 0x08AE4314u || a == 0x08AE0DA8u ? strip_stub : a == 0x08AE3E8Cu ? show_stub : a == 0x08B22EC0u ? strip_stub : nullptr; }
static void ovl_other(uint8_t*, recomp_context*) {}
static uint8_t g_booked[2];            // the charIds the battle statistics are written for
static void stats_stub(uint8_t*, recomp_context*);
static int g_regens = 0;
static void regen_stub(uint8_t*, recomp_context*) { g_regens++; }
FuncPtr dissidia_ovl_battle_lookup(uint32_t a) { return a == 0x08AEFBD8u ? regen_stub : a == 0x08AACC28u || a == 0x08AACD30u ? ovl_other : a == 0x08ADCFA0u ? stats_stub : nullptr; }
float dissidia_frame_ticks() { return 2.0f; }               // framerate.cpp: 30 Hz battle logic
float dissidia_own_clock_scale() { return 1.0f; }
thread_local uint32_t g_func_ring[32];
thread_local uint32_t g_func_ring_pos;
void psp_dump_func_ring(const char*) {}
static std::map<uint32_t, FuncPtr> g_hooks;
static std::string g_ms0;
std::string psp_path_to_host(const char* p) { std::string s(p); return g_ms0 + "/" + s.substr(5); }
uint32_t psp_hle_stub_addr_for_nid(uint32_t nid) { return nid == 0x50C4CD57u ? 0x089C5858u : nid == 0x8874DBE0u ? 0x089C5868u : nid == 0x9790B33Cu ? 0x089C5878u : 0; }
void psp_dispatch_register(uint32_t a, FuncPtr f) { g_hooks[a] = f; }
static uint32_t g_bump = 0x0A800000u;   // host heap blocks lie above the PSP user memory
uint32_t psp_kmem_bump_alloc_named(uint32_t size, const char*) { uint32_t a = g_bump; g_bump += (size + 0xFFu) & ~0xFFu; return a; }
uint8_t* R(uint32_t a) { return g_ram.data() + (a & 0x07FFFFFFu); }
void W16(uint32_t a, uint16_t v) { std::memcpy(R(a), &v, 2); }
uint16_t R16(uint32_t a) { uint16_t v; std::memcpy(&v, R(a), 2); return v; }
uint32_t R32_(uint32_t a) { uint32_t v; std::memcpy(&v, R(a), 4); return v; }
void W32(uint32_t a, uint32_t v) { std::memcpy(R(a), &v, 4); }

void stats_stub(uint8_t*, recomp_context* c) {
    const uint32_t slot = c->r[7];
    g_booked[0] = *R(R32_(R32_(slot) + 1444)); g_booked[1] = *R(R32_(R32_(R32_(slot + 4)) + 1444));
}

// originals
constexpr uint32_t BARTZ = 0x09100000u;
static int g_saverec_calls = 0, g_ablt_calls = 0; static int32_t g_ablt_a1 = -1, g_ablt_a2 = -1;
void orig_saverec(uint8_t*, recomp_context* ctx) { g_saverec_calls++; CHECK(ctx->r[5] == 9 || ctx->r[5] == 21); ctx->r[2] = ctx->r[5] == 9 ? BARTZ : BARTZ + 0x1000; }
void orig_saveidx(uint8_t*, recomp_context* ctx) { ctx->r[2] = 8; }
void orig_ablt(uint8_t*, recomp_context* ctx) { g_ablt_calls++; g_ablt_a1 = ctx->r[5]; g_ablt_a2 = ctx->r[6]; }
void orig_other(uint8_t*, recomp_context*) {}
static int g_hle_status = 3, g_party_inits = 0;
void hle_init(uint8_t*, recomp_context* ctx) { ctx->r[2] = 0; }
void hle_status(uint8_t*, recomp_context* ctx) { ctx->r[2] = g_hle_status; }
void hle_shutdown(uint8_t*, recomp_context* ctx) { ctx->r[2] = 0; }
void orig_party_init(uint8_t*, recomp_context*) { g_party_inits++; }
static uint8_t g_chance = 0;
// forms (nt_form.cpp)
constexpr uint32_t CHRP_AT = 0x09500000u, VIS = 0x09520000u;
static uint32_t g_job = 0, g_text_id = 0; static int g_job_loads = 0; static uint8_t g_events = 2;   // g_events: what the timelines do to the draw bones in a step, 2 = nothing
void orig_job_set(uint8_t*, recomp_context* c) { W32(c->r[4], c->r[5]); g_job = c->r[5]; }
void orig_job_load(uint8_t*, recomp_context*) { g_job_loads++; }
void orig_chrp(uint8_t* r, recomp_context* c) { c->r[2] = 0; for (uint32_t i = 0; i < 3; i++) if (r[(CHRP_AT + 0x90u * i) & 0x07FFFFFFu] == c->r[4]) c->r[2] = static_cast<int32_t>(CHRP_AT + 0x90u * i); }
void orig_text(uint8_t*, recomp_context* c) { g_text_id = c->r[7]; }
void orig_literal(uint8_t*, recomp_context* c) { g_text_id = static_cast<uint32_t>(c->r[6]); }
static std::vector<uint32_t> g_fx_started;
void orig_fx_start(uint8_t*, recomp_context* c) { CHECK(c->r[4] == 0x1234 && !c->r[6] && !c->r[7] && !c->r[8]); g_fx_started.push_back(static_cast<uint32_t>(c->r[5])); c->r[2] = 0x09553000; }
static uint32_t g_fx_ended = 0; static bool g_off_stage = false;
bool dissidia_tagteam_off_stage(uint32_t) { return g_off_stage; }
void orig_fx_end(uint8_t*, recomp_context* c) { g_fx_ended = static_cast<uint32_t>(c->r[4]); }
void orig_update(uint8_t*, recomp_context*) { if (g_events != 2) for (uint32_t i = 0; i < 2; i++) { *R(VIS + 3 * i + 1) = g_events; *R(VIS + 3 * i + 2) = g_events ? 0xFF : 0; } }
FuncPtr psp_dispatch_probe_lookup(uint32_t a) {
    if (a == 0x088C1B48u) return orig_job_set;
    if (a == 0x088C1B9Cu) return orig_job_load;
    if (a == 0x088B70C8u) return orig_chrp;
    if (a == 0x0887B3ECu) return orig_text;
    if (a == 0x0887D868u) return orig_literal;
    if (a == 0x08833910u) return orig_update;
    if (a == 0x088A6AA4u) return orig_fx_end;
    if (a == 0x088A9DE8u) return orig_fx_start;
    if (a == 0x088CB164u) return orig_saverec;
    if (a == 0x088CB3B4u) return orig_saveidx;
    if (a == 0x088B1CC0u) return orig_ablt;
    if (a == 0x089C5858u) return hle_init;
    if (a == 0x089C5868u) return hle_status;
    if (a == 0x089C5878u) return hle_shutdown;
    if (a == 0x088CB210u) return orig_party_init;
    return orig_other;
}

int main() {
    setenv("PSPRECOMP_ROSTER", "34 noc100 9;33 viv100 21", 1);
    dissidia_roster_init(g_ram.data());
    dissidia_roster_grid_install();
    dissidia_wpnp_install();
    CHECK(g_hooks.count(0x088CB164u) && g_hooks.count(0x088B1CC0u));
    recomp_context ctx{};

    // ablt: retail-sized table runs the original unchanged
    const uint32_t SRC = 0x09200000u;
    W32(SRC + 8, 790);
    ctx = recomp_context{}; ctx.r[4] = SRC; ctx.r[5] = 16 + 790 * 40; ctx.r[6] = 0x09300000;
    g_hooks[0x088B1CC0u](g_ram.data(), &ctx);
    CHECK(g_ablt_calls == 1 && g_ablt_a1 == 16 + 790 * 40 && R32_(0x089D7290u) == 0);
    // 824 records: copied to a host block, the original only does the ability.bin part
    W32(SRC + 8, 824); W16(SRC + 16, 0x0101); W16(SRC + 16 + 40, 0x220C); W16(SRC + 16 + 80, 0x2202); W16(SRC + 16 + 823 * 40, 0x40AA);
    ctx = recomp_context{}; ctx.r[4] = SRC; ctx.r[5] = 16 + 824 * 40; ctx.r[6] = 0x09300000;
    g_hooks[0x088B1CC0u](g_ram.data(), &ctx);
    const uint32_t blk = R32_(0x089D7290u);
    CHECK(g_ablt_calls == 2 && g_ablt_a1 == 0 && g_ablt_a2 == 0x09300000 && blk >= 0x0A000000u);
    CHECK(R32_(0x089D7294u) == blk + 16 && R32_(blk + 8) == 824 && R16(blk + 16) == 0x0101 && R16(blk + 16 + 823 * 40) == 0x40AA);
    std::printf("ablt hook ok (block %08X)\n", blk);

    // Bartz's record
    uint8_t* b = R(BARTZ);
    b[0] = 9; b[1] = 1;
    uint8_t* ab = b + 0x10;
    ab[0x762] = 9; ab[0x763] = 0;
    for (int s = 0; s < 5; s++) { ab[0xC6 * s + 0xB6] = 9; ab[0xC6 * s + 0] = 0x0C; ab[0xC6 * s + 0x5A] = 0x25; }
    for (int i = 0; i < 150; i++) W16(BARTZ + 0x10 + 0x3DE + 6 * i, 0xFFFF);
    W16(BARTZ + 0x10 + 0x3DE + 0, 0x090C); W16(BARTZ + 0x10 + 0x3DE + 6, 0x4025); W16(BARTZ + 0x10 + 0x3DE + 12, 0x0902);
    W16(BARTZ + 0x10 + 0x3DE + 14, 120);    // AP of 0x0902

    auto call = [&](uint32_t cid) { ctx = recomp_context{}; ctx.r[4] = 0x09400000; ctx.r[5] = cid; g_hooks[0x088CB164u](g_ram.data(), &ctx); return static_cast<uint32_t>(ctx.r[2]); };
    uint32_t n1 = call(34);
    CHECK(n1 >= 0x0A000000u && n1 != BARTZ);
    uint8_t* n = R(n1);
    CHECK(n[0] == 34 && n[1] == 1 && n[0x10 + 0x762] == 34);
    for (int s = 0; s < 5; s++) CHECK(n[0x10 + 0xC6 * s + 0xB6] == 34 && n[0x10 + 0xC6 * s] == 0x0C && n[0x10 + 0xC6 * s + 0x5A] == 0x25);
    CHECK(R16(n1 + 0x10 + 0x3DE) == 0x220C && R16(n1 + 0x10 + 0x3DE + 6) == 0x4025 && R16(n1 + 0x10 + 0x3DE + 12) == 0x2202);
    CHECK(R16(n1 + 0x10 + 0x3DE + 14) == 120 && R16(n1 + 0x10 + 0x3DE + 18) == 0xFFFF);
    CHECK(b[0] == 9 && R16(BARTZ + 0x10 + 0x3DE) == 0x090C);   // like's record untouched
    // Bartz levels up while Noctis is untouched: Noctis follows
    b[1] = 5;
    uint32_t n2 = call(34);
    CHECK(n2 == n1 && n[1] == 5);
    // the game writes Noctis's record (Abilities screen commit): kept from now on
    n[0x10 + 0x763] = 2; n[0x10 + 0xC6 * 2 + 3] = 0x01;
    b[1] = 7;
    uint32_t n3 = call(34);
    CHECK(n3 == n1 && n[0x10 + 0x763] == 2 && n[0x10 + 0xC6 * 2 + 3] == 0x01 && n[1] == 5);
    call(34);
    CHECK(n[0x10 + 0x763] == 2 && n[1] == 5);
    // charId 33 has its own slot
    uint32_t v = call(33);
    CHECK(v == n1 - 0x778u && R(v)[0] == 33);
    (void)v;
    std::printf("saverec hook ok (charId 34 at %08X, 33 at %08X)\n", n1, v);
    // a retail charId goes straight to the original
    ctx = recomp_context{}; ctx.r[5] = 9; g_hooks[0x088CB164u](g_ram.data(), &ctx);
    CHECK(static_cast<uint32_t>(ctx.r[2]) == BARTZ);

    // ---------------- persistence ----------------
    std::string tmpl = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/roster_ms0_XXXXXX";
    std::vector<char> tb(tmpl.begin(), tmpl.end()); tb.push_back(0);
    CHECK(mkdtemp(tb.data()) != nullptr);
    g_ms0 = tb.data();
    const std::string SD = g_ms0 + "/PSP/SAVEDATA";
    auto put_file = [](const std::string& path, const std::vector<uint8_t>& d) {
        for (size_t i = 1; i < path.size(); i++) if (path[i] == '/') ::mkdir(path.substr(0, i).c_str(), 0755);
        std::ofstream f(path, std::ios::binary); f.write(reinterpret_cast<const char*>(d.data()), d.size());
    };
    auto get_file = [](const std::string& path) { std::vector<uint8_t> v; read_host_file(path, &v); return v; };
    std::vector<uint8_t> save0(kMainSaveBytes), save1(kMainSaveBytes);
    for (size_t i = 0; i < save0.size(); i++) { save0[i] = uint8_t(i * 7); save1[i] = uint8_t(i * 11); }
    put_file(SD + "/ULES01505GameData00/DISSIDIA.BIN", save0);
    const uint32_t OBJ = 0x09600000u, P = OBJ + 0x1E0u, CODE = 0x09500000u, NAMES = 0x09500100u;
    W32(0x089D6010u, CODE); std::memcpy(R(CODE), "ULES01505", 10);
    W32(0x089D712Cu, OBJ);
    auto param = [&](uint32_t mode, const char* save, int32_t result, uint32_t size = kMainSaveBytes, const char* game = "ULES01505", uint32_t names = 0) {
        std::memset(R(P), 0, 0x600);
        W32(P + 0x30, mode); W32(P + 0x1C, static_cast<uint32_t>(result)); W32(P + 0x7C, size); W32(P + 0x60, names);
        std::strcpy(reinterpret_cast<char*>(R(P + 0x3C)), game); std::strcpy(reinterpret_cast<char*>(R(P + 0x4C)), save);
        std::strcpy(reinterpret_cast<char*>(R(P + 0x64)), "DISSIDIA.BIN");
    };
    auto run_sd = [&](bool via_shutdown = false) {
        ctx = recomp_context{}; ctx.r[4] = P; g_hooks[0x089C5858u](g_ram.data(), &ctx); CHECK(ctx.r[2] == 0);
        g_hle_status = via_shutdown ? 2 : 3;
        ctx = recomp_context{}; g_hooks[0x089C5868u](g_ram.data(), &ctx);
        ctx = recomp_context{}; g_hooks[0x089C5868u](g_ram.data(), &ctx);
        ctx = recomp_context{}; g_hooks[0x089C5878u](g_ram.data(), &ctx);
    };
    const uint32_t noc = n1;              // charId 34's private record (OWN since the commit above)
    const std::string SIDE0 = g_ms0 + "/PSP/ROSTER/ULES01505GameData00_DISSIDIA.BIN.roster";
    const std::string SIDE1 = g_ms0 + "/PSP/ROSTER/ULES01505GameData01_DISSIDIA.BIN.roster";
    CHECK(g_saverec_state[34 - kFirstNew] == REC_OWN && g_saverec_state[33 - kFirstNew] == REC_FOLLOW);
    // 1. a save writes the sidecar with charId 34 only (33 still follows its like)
    param(1, "GameData00", 0); run_sd();
    std::vector<uint8_t> side = get_file(SIDE0);
    CHECK(side.size() == 0x60 + (8 + 0x778) + 8 && side[0x60] == 34 && side[0x61] == 9);
    std::vector<uint8_t> saved(R(noc), R(noc) + 0x778);
    CHECK(std::memcmp(side.data() + 0x68, saved.data(), 0x778) == 0);
    std::vector<SidecarRecord> recs;
    CHECK(sidecar_decode(side, fnv1a64(save0.data(), save0.size()), kMainSaveBytes, &recs).empty() && recs.size() == 1);
    // 2. "restart": nothing kept in memory, the record follows Bartz again
    reset_extra_records(); std::memset(R(noc), 0, 0x778);
    b[1] = 42; call(34);
    CHECK(R(noc)[1] == 42 && R(noc)[0x10 + 0x763] == 0);
    // and loading the save brings back the saved record (mode 0 at boot), which then stays the character's own
    param(0, "GameData00", 0); run_sd();
    CHECK(std::memcmp(R(noc), saved.data(), 0x778) == 0 && g_saverec_state[34 - kFirstNew] == REC_OWN);
    b[1] = 50; call(34);
    CHECK(std::memcmp(R(noc), saved.data(), 0x778) == 0);
    R(BARTZ + 0x1000)[1] = 9; CHECK(R(call(33))[1] == 9);   // charId 33 is not in the sidecar: follows its like (21)
    // 3. the save file changed without the sidecar (another emulator, an older build): ignored, follow the like
    std::vector<uint8_t> other = save0; other[100] ^= 1; put_file(SD + "/ULES01505GameData00/DISSIDIA.BIN", other);
    param(4, "GameData00", 0); run_sd();
    CHECK(g_saverec_state[34 - kFirstNew] == REC_FOLLOW); call(34); CHECK(R(noc)[1] == 50 && R(noc)[0] == 34);
    put_file(SD + "/ULES01505GameData00/DISSIDIA.BIN", save0);
    // 4. a damaged sidecar: ignored
    side[0x70] ^= 0xFF; put_file(SIDE0, side);
    param(0, "GameData00", 0); run_sd();
    CHECK(g_saverec_state[34 - kFirstNew] == REC_FOLLOW);
    side[0x70] ^= 0xFF; put_file(SIDE0, side);
    std::vector<uint8_t> trunc(side.begin(), side.end() - 9); put_file(SIDE0, trunc);
    param(0, "GameData00", 0); run_sd(); CHECK(g_saverec_state[34 - kFirstNew] == REC_FOLLOW);
    put_file(SIDE0, side);
    param(0, "GameData00", 0); run_sd(true);          // the shutdown fallback handles it too
    CHECK(g_saverec_state[34 - kFirstNew] == REC_OWN && std::memcmp(R(noc), saved.data(), 0x778) == 0);
    // 5. two slots: a list save to slot 01 (the dialog-less path picks the newest data file of the name list)
    R(noc)[1] = 77;                                     // Noctis levels up in this session
    std::strcpy(reinterpret_cast<char*>(R(NAMES)), "GameData00"); std::strcpy(reinterpret_cast<char*>(R(NAMES + 20)), "GameData01");
    R(NAMES + 40)[0] = 0;
    ::sleep(1); put_file(SD + "/ULES01505GameData01/DISSIDIA.BIN", save1);
    param(5, "", 0, kMainSaveBytes, "ULES01505", NAMES); run_sd();
    std::vector<uint8_t> side1 = get_file(SIDE1);
    CHECK(side1.size() == side.size() && side1[0x60 + 8 + 1] == 77);
    CHECK(get_file(SIDE0) == side);                    // slot 00's sidecar untouched
    param(4, "GameData00", 0); run_sd();                // load slot 00: level as saved there
    CHECK(R(noc)[1] == saved[1]);
    param(4, "GameData01", 0); run_sd();
    CHECK(R(noc)[1] == 77);
    // 6. New Game (FUN_088CB210 on the live save object): follow the like again; a scratch object does not count
    ctx = recomp_context{}; ctx.r[4] = 0x09700000; g_hooks[0x088CB210u](g_ram.data(), &ctx);
    CHECK(g_saverec_state[34 - kFirstNew] == REC_OWN);
    ctx = recomp_context{}; ctx.r[4] = OBJ + 0xF58; g_hooks[0x088CB210u](g_ram.data(), &ctx);
    CHECK(g_party_inits == 2 && g_saverec_state[34 - kFirstNew] == REC_FOLLOW);
    // a new game saved into slot 00: its sidecar now has no extra record
    put_file(SD + "/ULES01505GameData00/DISSIDIA.BIN", save1);
    param(3, "GameData00", 0); run_sd();
    std::vector<uint8_t> side0b = get_file(SIDE0);
    CHECK(side0b.size() == 0x68 && sidecar_decode(side0b, fnv1a64(save1.data(), save1.size()), kMainSaveBytes, &recs).empty() && recs.empty());
    // 7. ignored: a failed load, the earlier game's save (data import), a listing
    const std::vector<uint8_t> before = get_file(SIDE1);
    R(noc)[1] = 5; g_saverec_state[34 - kFirstNew] = REC_OWN;
    param(4, "GameData01", 1); run_sd();                                   // cancelled
    param(4, "GameData01", 0, 0x1234, "ULUS10437"); run_sd();              // import
    param(11, "GameData01", 0); run_sd();                                  // LIST
    param(5, "GameData01", int32_t(0x80110385)); run_sd();                 // save failed
    CHECK(R(noc)[1] == 5 && g_saverec_state[34 - kFirstNew] == REC_OWN && get_file(SIDE1) == before);
    std::printf("persistence ok (%s)\n", g_ms0.c_str());
    // 8. the extras know all of their own abilities: ids owned by the charId fill free learned rows, once each
    {
        reset_extra_records();
        const uint32_t recs = R32_(0x089D7294u);
        auto own = [&](int r, uint16_t id, uint8_t owner) { W16(recs + 40 * r, id); R(recs + 40 * r)[0x1B] = owner; };
        own(5, 0x2208, 34); own(6, 0x220C, 34); own(7, 0x2105, 33);
        const uint32_t nl = call(34);
        const uint32_t L = nl + 0x10 + 0x3DE;
        CHECK(R16(L) == 0x220C && R16(L + 6) == 0x4025 && R16(L + 12) == 0x2202);        // the like's learned rows kept
        CHECK(R16(L + 18) == 0x2208 && R16(L + 24) == 0xFFFF);                             // 0x220C not added twice
        call(34); CHECK(R16(L + 18) == 0x2208 && R16(L + 24) == 0xFFFF);                   // idempotent, still followed
        CHECK(g_saverec_state[34 - kFirstNew] == REC_FOLLOW);
        for (int i = 0; i < 150; i++) W16(BARTZ + 0x1000 + 0x10 + 0x3DE + 6 * i, 0xFFFF);  // Shantotto's list: empty
        const uint32_t vl = call(33) + 0x10 + 0x3DE;
        CHECK(R16(vl) == 0x2105 && R16(vl + 6) == 0xFFFF);                                  // only its own ids
        // a computer fighter's record and tables: an extra has its like's rows and learns its own abilities, the others are left alone
        W32(0x089DD4C0u, 1);
        auto by = [&](uint32_t fn, int reg, int cid) { ctx = recomp_context{}; ctx.r[reg] = cid; g_hooks[fn](g_ram.data(), &ctx); return static_cast<int>(ctx.r[reg]); };
        CHECK(by(0x088C0A20u, 4, 34) == 9 && by(0x088C0A20u, 4, 33) == 21 && by(0x088C0A20u, 4, 1) == 1);
        CHECK(by(0x088B3958u, 4, 34) == 9 && by(0x088B3958u, 4, 9) == 9);                   // assist row
        {   // the Assist page's strip: an added character in the list goes behind the last one, once
            constexpr uint32_t OBJ = 0x09210000u, ST = 0x09211000u;
            W32(OBJ + 2128, ST); W32(ST + 1464, 2); W32(ST + 1844, 9); W32(ST + 1852, 34); W32(ST + 1484, 7);
            for (int i = 0; i < 7; i++) W16(ST + 1492 + 2 * i, i ? 0xFFFF : 9);
            for (int k = 0; k < 2; k++) {
                ctx = recomp_context{}; ctx.r[4] = OBJ; g_hooks[0x08AE4314u](g_ram.data(), &ctx);
                CHECK(R16(ST + 1494) == 34 && R16(ST + 1574) == 1 && R16(ST + 1496) == 0xFFFF && R16(ST + 1484) == 7);
            }
        }
        {   // its attacks there have the names of its own abilities with the like's commands; a retail character's stay
            const uint32_t like = R32_(0x089D7294u), own = like + 40;                      // (the first two rows of the table, put back afterwards)
            const std::vector<uint8_t> was(R(like), R(like) + 80);
            for (uint32_t a : {like, own}) { W16(a + 2, a == own ? 0x7002 : 0x7001); W16(a + 0xC, 0x7ABC); W16(a + 0x1A, a == own ? 34 << 8 : 9 << 8); }
            g_show_stub = g_hooks[0x08AE0DA8u];
            auto name = [&](int cid, int text) { ctx = recomp_context{}; ctx.r[5] = cid; ctx.r[6] = text; g_hooks[0x08AE3E8Cu](g_ram.data(), &ctx); return static_cast<int>(ctx.r[6]); };
            CHECK(name(34, 0x7001) == 0x7002 && name(9, 0x7001) == 0x7001 && name(34, 0x7003) == 0x7003);
            std::copy(was.begin(), was.end(), R(like));
        }
        for (uint32_t fn : {0x08AACC28u, 0x08AACD30u}) CHECK(by(fn, 5, 34) == 9 && by(fn, 5, 31) == 31);
        W32(0x089DD4C0u, 2); CHECK(by(0x08AACC28u, 5, 34) == 34); W32(0x089DD4C0u, 1);       // the menu has other code there
        constexpr uint32_t REC = 0x09200000u;
        for (int cid : {34, 9}) {
            for (int i = 0; i < 150; i++) W16(REC + 0x10 + 0x3DE + 6 * i, 0xFFFF);
            ctx = recomp_context{}; ctx.r[5] = REC + 0x10; ctx.r[6] = cid; g_hooks[0x088B3EDCu](g_ram.data(), &ctx);
            CHECK(R16(REC + 0x10 + 0x3DE) == (cid == 34 ? 0x2208 : 0xFFFF) && R16(REC + 0x10 + 0x3DE + 12) == 0xFFFF);
        }
        {   // learns=level: what his 'chrl' row gives at a higher level waits for it, the rest is his from the start
            constexpr uint32_t CHRL = 0x09230000u;
            W32(0x089D7360u, CHRL); W32(0x089D7364u, CHRL + 16); W32(CHRL + 8, 1);
            W32(CHRL + 16, 34); W32(CHRL + 20, 2); W32(CHRL + 24, CHRL + 64);
            const uint8_t ents[16] = {1, 0, 0x25, 0x40, 0xFF, 0xFF, 0xFF, 0xFF, 9, 0, 0x20, 0x40, 0x08, 0x22, 0xFF, 0xFF};
            std::memcpy(R(CHRL + 64), ents, 16);
            for (Entry& e : g_entries) if (e.charId == 34) e.by_level = true;
            auto known = [&](uint32_t rec, uint16_t id) { int n = 0; for (int i = 0; i < 150; i++) n += R16(rec + 0x10 + 0x3DE + 6 * i) == id; return n; };
            reset_extra_records();
            W16(BARTZ + 0x10 + 0x3DE + 18, 0x0908); W16(BARTZ + 0x10 + 0x3DE + 20, 77); W16(BARTZ + 0x10 + 0x3DE + 24, 0x0977); R(BARTZ)[0x10 + 4] = 0x08;   // the like knows and wears (a mod's) 08, and 77 that the other has no record of
            for (int lv : {8, 9, 60}) {
                R(BARTZ)[1] = static_cast<uint8_t>(lv);
                const uint32_t rec = call(34);
                CHECK(known(rec, 0x2277) == 0 && R(rec)[0x10 + 4] == (lv >= 9 ? 0x08 : 0xFF) && R(rec)[0x10] == 0x0C && R(rec)[0x10 + 0x5A] == 0x25);
                CHECK(known(rec, 0x2208) == (lv >= 9) && known(rec, 0x220C) == 1);
                for (int i = 0; i < 150; i++) W16(REC + 0x10 + 0x3DE + 6 * i, 0xFFFF);      // the computer's: its level is an argument
                ctx = recomp_context{}; ctx.r[5] = REC + 0x10; ctx.r[6] = 34; ctx.r[7] = lv; g_hooks[0x088B3EDCu](g_ram.data(), &ctx);
                CHECK(known(REC, 0x2208) == (lv >= 9) && known(REC, 0x220C) == 1);
            }
            {   // a record of his own loses nothing, whatever the table says
                const uint32_t rec = call(34);
                R(rec)[0x10 + 0x763] = 1; W16(rec + 0x10 + 0x3DE + 6 * 20, 0x2277); call(34); CHECK(known(call(34), 0x2277) == 1);
            }
            for (Entry& e : g_entries) e.by_level = false;
            reset_extra_records();
        }
        {   // the battle statistics have 35 places: an added character's fight is booked on 0, a retail one's on himself, and the fighters keep their ids
            constexpr uint32_t S = 0x09240000u;
            for (int i = 0; i < 2; i++) { W32(S + 16 * i, S + 0x1000 * (i + 1)); W32(S + 16 * i + 4, S + 16 * (1 - i)); W32(S + 0x1000 * (i + 1) + 1444, S + 64 + i); }
            for (const auto& ids : {std::array<uint8_t, 2>{35, 9}, {9, 36}, {35, 35}, {32, 34}}) {
                R(S + 64)[0] = ids[0]; R(S + 65)[0] = ids[1];
                ctx = recomp_context{}; ctx.r[7] = S; g_hooks[0x08ADCFA0u](g_ram.data(), &ctx);
                for (int i = 0; i < 2; i++) CHECK(g_booked[i] == (ids[i] < 35 ? ids[i] : 0) && R(S + 64 + i)[0] == ids[i]);
            }
        }
        own(5, 0, 0); own(6, 0, 0); own(7, 0, 0);
        std::printf("learn-all ok\n");
    }
    // 9. a character's record follows its code, not its charId: saved with Noctis at 34, loaded after a reinstall that
    // gave Noctis 33 and the other mod 34. Noctis gets his record (moved to 33); the mod now at 34 does not get it.
    {
        reset_extra_records();
        call(34);
        R(noc)[1] = 61; g_saverec_state[34 - kFirstNew] = REC_OWN;
        W16(noc + 0x10 + 0x3DE, 0x220C);
        param(3, "GameData00", 0); run_sd();
        std::vector<uint8_t> sc = get_file(SIDE0);
        CHECK(sc.size() == 0x60 + (8 + 0x778) + 8 && sc[0x60] == 34 && sc[0x61] == 9 && std::memcmp(sc.data() + 0x62, "noc100", 6) == 0);
        Entry* en = nullptr; Entry* ev = nullptr;
        for (Entry& e : g_entries) { if (e.code == "noc100") en = &e; if (e.code == "viv100") ev = &e; }
        CHECK(en && ev && en->charId == 34 && ev->charId == 33);
        en->charId = 33; ev->charId = 34;
        const uint32_t noc33 = noc - 0x778u;               // charId 33's private record
        param(0, "GameData00", 0); run_sd();
        CHECK(g_saverec_state[33 - kFirstNew] == REC_OWN && g_saverec_state[34 - kFirstNew] == REC_FOLLOW);
        const uint8_t* m = R(noc33);
        CHECK(m[0] == 33 && m[1] == 61 && m[0x10 + 0x762] == 33);
        for (int s = 0; s < 5; s++) CHECK(m[0x10 + 0xC6 * s + 0xB6] == 33);
        CHECK(R16(noc33 + 0x10 + 0x3DE) == 0x210C && R16(noc33 + 0x10 + 0x3DE + 6) == 0x4025);   // own ids moved, shared kept
        R(BARTZ + 0x1000)[1] = 12; CHECK(R(call(34))[1] == 12 && R(noc)[0] == 34);            // the mod at 34 follows its like
        // an older sidecar (no codes): by charId, and only for the same like. charId 34 is now a mod based on 21: skipped
        std::vector<SidecarRecord> rs;
        std::vector<uint8_t> cur = get_file(SD + "/ULES01505GameData00/DISSIDIA.BIN");
        CHECK(sidecar_decode(sc, fnv1a64(cur.data(), cur.size()), kMainSaveBytes, &rs).empty() && rs.size() == 1 && rs[0].code == "noc100");
        rs[0].code.clear();
        put_file(SIDE0, sidecar_encode(fnv1a64(cur.data(), cur.size()), kMainSaveBytes, "ULES01505GameData00", "DISSIDIA.BIN", rs));
        param(0, "GameData00", 0); run_sd();
        CHECK(g_saverec_state[33 - kFirstNew] == REC_FOLLOW && g_saverec_state[34 - kFirstNew] == REC_FOLLOW);
        en->charId = 34; ev->charId = 33;                  // and with Noctis back at 34 the same old sidecar is his
        param(0, "GameData00", 0); run_sd();
        CHECK(g_saverec_state[34 - kFirstNew] == REC_OWN && R(noc)[1] == 61 && R(noc)[0] == 34);
        // a character that is not installed keeps its record through a load and a save, and gets it back when it returns
        param(3, "GameData00", 0); run_sd();                                   // saved with codes again
        en->code = "zzz100";                                                   // Noctis's folder removed, another mod at 34
        param(0, "GameData00", 0); run_sd();
        CHECK(g_saverec_state[34 - kFirstNew] == REC_FOLLOW && g_parked.size() == 1 && g_parked[0].code == "noc100");
        put_file(SD + "/ULES01505GameData00/DISSIDIA.BIN", save0);             // the player plays on and saves
        param(3, "GameData00", 0); run_sd();
        sc = get_file(SIDE0);
        CHECK(sidecar_decode(sc, fnv1a64(save0.data(), save0.size()), kMainSaveBytes, &rs).empty() && rs.size() == 1 &&
              rs[0].code == "noc100" && rs[0].rec[1] == 61);
        en->code = "noc100"; en->charId = 33; ev->charId = 34;                // back, in another slot
        param(0, "GameData00", 0); run_sd();
        CHECK(g_parked.empty() && g_saverec_state[33 - kFirstNew] == REC_OWN && R(noc33)[1] == 61 && R(noc33)[0] == 33);
        ctx = recomp_context{}; ctx.r[4] = OBJ + 0xF58; g_hooks[0x088CB210u](g_ram.data(), &ctx);   // New Game drops parked ones too
        CHECK(g_parked.empty());
        en->charId = 34; ev->charId = 33;
        std::printf("charId-independent records ok\n");
    }
    {   // charge=: the game's hold test says no on the tick of the press and then forgets the press, so it is not asked at tick 0
        constexpr uint32_t A = 0x09400000u, INFO = 0x09402000u, ROW = 0x09402100u;
        static int asked; asked = 0;
        static bool at_press; at_press = true;
        Entry e; e.charId = 34; e.ncharge = 1; e.charges[0].motion = 107; e.charges[0].max = 78.0f;
        const auto keep = g_entries; g_entries.assign(1, e);
        g_hp_held = [](uint8_t*, recomp_context* c) { asked++; c->r[2] = at_press ? 0 : 1; };
        W32(OVL_BASE, 1); W32(A + ACTOR_INFO, INFO); *R(INFO + 6u) = 34; W32(A + ACT_SCRIPT_ROW, ROW); W16(A + ACT_SCRIPT, 5); W16(ROW, 5); W16(ROW + 2u, 107);
        const auto tick = [&](float t) { std::memcpy(R(A + ACT_MOTION_T), &t, 4); recomp_context c{}; charge_tick(g_ram.data(), &c, A); };
        tick(0.0f); at_press = false; tick(2.0f);
        const ChargeRun* run = nullptr;
        for (const ChargeRun& x : g_charge) if (x.actor == A) run = &x;
        CHECK(asked == 1 && run && run->rel_t < 0.0f && !run->fired);   // still held
        g_entries = keep; g_hp_held = nullptr;
        std::printf("charge start ok\n");
    }
    {   // Customization's EX Mode page: an extra has the row of Chaos (23), with his own texts (ex=) or as the one he is based on; Chaos' row is not touched for anybody else
        const uint32_t T = 0x08B23F28u, BOOK = 0x0A700000u, WHO = 0x0A700400u;
        W32(0x08B01CF8u, BOOK); W32(BOOK + 320u, WHO);
        for (uint32_t i = 0; i < 32; i++) { W32(T + 32 * i, i + 1); for (uint32_t k = 2; k < 16; k++) W16(T + 32 * i + 2 * k, static_cast<uint16_t>(100 * i + k)); }
        const auto cell = [&](uint32_t row, uint32_t k) { int16_t v; std::memcpy(&v, R(T + 32 * row + 2 * k), 2); return v; };
        Entry* e = const_cast<Entry*>(extra_of(34)); CHECK(e);
        recomp_context ctx{};
        W32(WHO, 9); exmode_page_wrap(g_ram.data(), &ctx); CHECK(cell(22, 0) == 23 && cell(22, 2) == 2202);
        W32(WHO, 34); exmode_page_wrap(g_ram.data(), &ctx);
        CHECK(cell(22, 0) == 34 && cell(22, 1) == 0); for (uint32_t k = 2; k < 16; k++) CHECK(cell(22, k) == cell(8, k));
        e->ex_first = 82; e->ex_n = 3; exmode_page_wrap(g_ram.data(), &ctx);
        const int16_t want[7] = {82, -1, 23, 68, 83, 84, -1};
        for (uint32_t k = 0; k < 14; k++) CHECK(cell(22, 2 + k) == want[k % 7]);
        e->ex_first = -1;
    }
    {   // "VS <name>": an extra has a row with his own code and the text animations of the one he is based on; the game's rows stay as they are
        g_orig_vsname = [](uint8_t*, recomp_context* c) {
            c->r[2] = 0; for (uint32_t i = 0; i < 32; i++) if (cust_rd32(g_ram.data(), 0x0A700000u + 12u * i) == static_cast<uint32_t>(c->r[5])) c->r[2] = static_cast<int32_t>(0x0A700000u + 12u * i); };
        for (uint32_t i = 0; i < 32; i++) { W32(0x0A700000u + 12 * i, i + 1); W32(0x0A700004u + 12 * i, 0x0A701000u + i); W32(0x0A700008u + 12 * i, 0x10000u * (i + 1) + i); }
        const Entry* e = extra_of(34); recomp_context ctx{};
        ctx.r[5] = 34; vsname_hook(g_ram.data(), &ctx);
        const uint32_t row = static_cast<uint32_t>(ctx.r[2]); CHECK(row == DISSIDIA_TBL_VSNAME + 12u);
        CHECK(cust_rd32(g_ram.data(), row) == 34 && cust_rd32(g_ram.data(), row + 4) == e->str_addr && cust_rd32(g_ram.data(), row + 8) == 0x10000u * 9u + 8u);
        ctx.r[5] = 9; vsname_hook(g_ram.data(), &ctx); CHECK(static_cast<uint32_t>(ctx.r[2]) == 0x0A700000u + 96u && cust_rd32(g_ram.data(), 0x0A700000u + 96u) == 9);
        ctx.r[5] = 40; vsname_hook(g_ram.data(), &ctx); CHECK(ctx.r[2] == 0);   // nobody's charId: as the game does
    }
    {   // forms: two packages with a record each, the game's ten as they are; the drain; the parts; the second page of his record
        const uint32_t TABLE = 0x09510000u, MANAGER = 0x09511000u, LIST = 0x09511100u, A = 0x09530000u, MODULE = 0x09540000u, MODEL = 0x09541000u, STATUS = 0x09542000u, SCENE = 0x09543000u;
        W32(0x089D7438u, MANAGER); W32(MANAGER, 0); W32(TABLE, 4); W32(TABLE + 4, 10);
        for (uint32_t i = 0; i < 10; i++) for (uint32_t k = 0; k < 0x70; k++) *R(TABLE + 8 + 0x70 * i + k) = static_cast<uint8_t>(k ? 31 * i + k : i);
        std::string rec(224, 'f');
        rec.replace(0, 14, "00000200000001");                  // (two forms; +6 is the key's business)
        for (int f = 0; f < 3; f++) rec.replace(2 * (0x10 + 0x20 * f + 0xC), 2, "00");
        CHECK(!dissidia_nt_form_token(36, "warp", "1"));
        dissidia_nt_form_install();  // no package with a form: nothing is hooked
        CHECK(!g_hooks.count(0x088B70C8u) && !g_hooks.count(0x08833910u));
        CHECK(dissidia_nt_form_token(36, "form", "ex," + rec + ",Combine:Angel_Wing") && dissidia_nt_form_token(40, "form", "always," + rec));
        CHECK(dissidia_nt_form_token(36, "form", "ex,1234") && dissidia_nt_form_token(41, "form", "never," + rec));   // (wrong ones: said, and nothing changes)
        CHECK(dissidia_nt_form_token(36, "formdrain", "16,24,36,900") && dissidia_nt_form_token(36, "formparts", "70,71:72"));
        dissidia_nt_form_install();
        recomp_context c{};
        c.r[4] = TABLE; c.r[5] = 8 + 10 * 0x70; g_hooks.at(0x088C1B9Cu)(g_ram.data(), &c);
        CHECK(!g_job_loads && R32_(MANAGER) == g_job && R32_(g_job + 4) == 12 && std::memcmp(R(g_job + 8), R(TABLE + 8), 10 * 0x70) == 0);
        const uint32_t ex = g_job + 8 + 10 * 0x70, lr = ex + 0x70;
        CHECK(*R(ex) == 36 && *R(ex + 2) == 2 && *R(ex + 6) == 0 && R16(ex + 0x18) == 0x7C90 && R16(ex + 0x38) == 0x7C91);
        CHECK(*R(lr) == 40 && *R(lr + 6) == 1 && R16(lr + 0x18) == 0xFFFF);
        g_hooks.at(0x088C1B9Cu)(g_ram.data(), &c); CHECK(g_job_loads == 1);      // loaded already: the game's own way
        for (uint32_t i = 0; i < 3; i++) { *R(CHRP_AT + 0x90 * i) = static_cast<uint8_t>(i ? 32 + 4 * i : 7); *R(CHRP_AT + 0x90 * i + 8) = i ? 0xFF : 0; W32(CHRP_AT + 0x90 * i + 12, i ? 0x10000u + (i == 2 ? 0xAu : 0u) : 0x408u); }
        for (int id : {7, 36, 40}) { c.r[4] = id; g_hooks.at(0x088B70C8u)(g_ram.data(), &c); }
        CHECK(*R(CHRP_AT + 8) == 0 && R32_(CHRP_AT + 12) == 0x408u);
        CHECK(*R(CHRP_AT + 0x98) == 36 && R32_(CHRP_AT + 0x9C) == 0x1000Au);
        CHECK(*R(CHRP_AT + 0x128) == 40 && R32_(CHRP_AT + 0x12C) == 0x10000u);
        W32(LIST, 1); c.r[4] = LIST; c.r[7] = 0x7C91; g_hooks.at(0x0887B3ECu)(g_ram.data(), &c);
        CHECK(R16(g_text_id) == 'A' && R16(g_text_id + 10) == ' ' && R16(g_text_id + 20) == 0);
        c.r[4] = LIST; c.r[7] = 79; g_hooks.at(0x0887B3ECu)(g_ram.data(), &c); CHECK(g_text_id == 79);

        const auto put = [&](uint32_t a, float v) { std::memcpy(R(a), &v, 4); };
        W32(0x089D6A10u, SCENE); W32(0x089DD4C0u, 1); W32(A + 0x394, MODEL); W32(A + 0x52C, STATUS); W32(A + 0x534, MODULE); W32(A + 0x5A4, CHRP_AT + 0x90); W32(A + 0xD5C, ex);
        W32(MODEL + 0x10C, VIS); *R(MODEL + 0x8E) = 4; for (uint32_t i = 0; i < 12; i++) *R(VIS + i) = 0xFF;
        *R(VIS) = 71; *R(VIS + 1) = 1; *R(VIS + 3) = 72; *R(VIS + 4) = 1;
        W32(STATUS + 0xC, 10000); W32(LIST, A);
        float now = 0; bool stands = false;
        const auto step = [&](int form) { if (!stands) now += 2; put(SCENE + 0x60, now); *R(A + 0xD60) = static_cast<uint8_t>(form); c.r[4] = A; g_hooks.at(0x08833910u)(g_ram.data(), &c); };
        const auto lost = [&] { return static_cast<int>(R32_(STATUS + 8)); };
        const auto shown = [&](int bone) { for (uint32_t i = 0; i < 4; i++) if (*R(VIS + 3 * i) == bone) return static_cast<int>(*R(VIS + 3 * i + 1)); return -1; };
        const auto regen = [&] { c.r[5] = LIST; const int was = g_regens; g_hooks.at(0x08AEFBD8u)(g_ram.data(), &c); return g_regens - was; };
        put(MODULE + 0x30C, 5000); *R(A + 0xD61) = 1;           // (what a battle before left there)
        for (int i = 0; i < 100; i++) step(0);
        CHECK(!lost() && shown(70) == 0 && shown(71) == 1 && regen() == 1);
        g_events = 0; step(0); CHECK(shown(71) == 0); g_events = 2;       // form 0: his timelines may stow the weapon
        step(1); CHECK(shown(70) == 1 && shown(71) == 0 && shown(72) == 0 && regen() == 0);
        g_events = 1; step(1); CHECK(shown(71) == 0); g_events = 2;       // form 1: no timeline brings it back
        for (int i = 2; i < 18; i++) step(1);
        CHECK(!lost()); step(1); CHECK(lost() == 160);          // tick 36
        stands = true; for (int i = 0; i < 100; i++) step(1);
        CHECK(lost() == 160); stands = false;
        for (int i = 18; i < 450; i++) step(1);
        CHECK(lost() == 25 * 160);                              // tick 900, the last of the first rate
        for (int i = 0; i < 18; i++) step(1);
        CHECK(lost() == 25 * 160 + 240);
        step(0); CHECK(shown(70) == 0 && shown(71) == 1 && regen() == 1);
        for (int i = 0; i < 100; i++) step(0);
        CHECK(lost() == 4240); step(1);
        for (int i = 0; i < 18; i++) step(1);
        CHECK(lost() == 4400);                                  // anew: the first rate
        W32(STATUS + 8, 9900); for (int i = 0; i < 500; i++) step(1);
        CHECK(lost() == 9999);
        W32(STATUS + 8, 10000); for (int i = 0; i < 50; i++) step(1);
        CHECK(lost() == 10000);                                 // beaten
        // EX Mode: the glowing part takes the shown one's place in form 1 as soon as the game shows the EX parts (state 3); the light that stays is out of sight in an EX Burst and ends with a KO
        const uint32_t EX = A + 0x784, LIGHT = 0x09550000u, FREC = 0x09551000u, BURST = 0x09552000u;
        const auto size = [&] { float v; std::memcpy(&v, R(LIGHT + 0x20), 4); const float had = R32_(LIGHT + 0xDC) & 0x10u ? v : -1.f; W32(LIGHT + 0xDC, 1); return had; };      // (the game takes the flag away)
        for (uint32_t i = 0; i < 3; i++) W32(LIGHT + 0x18 + 4 * i, 0x3F800000u);
        CHECK(dissidia_nt_form_token(36, "formparts", "70,71:72,73")); W32(STATUS + 8, 0);
        step(1); CHECK(shown(70) == 1 && shown(73) <= 0);
        W32(EX, A); W32(EX + 4, 1); *R(A + 0x5B2) = 4; step(1); CHECK(shown(70) == 1 && shown(73) <= 0);       // (the flash before)
        W32(EX + 4, 3); W32(EX + 0x6C, 1); W32(EX + 0x2C, LIGHT); W32(LIGHT + 0xC0, FREC); W32(LIGHT + 0xD0, A + 0x4C8); W32(FREC + 0x34, 2); W32(0x08A405E0u, BURST);
        step(1); CHECK(shown(70) == 0 && shown(73) == 1 && shown(71) == 0 && size() == -1.f);                   // (nothing to change: the light is left alone)
        step(0); CHECK(shown(70) == 0 && shown(73) == 0 && shown(71) == 1);
        W32(BURST + 0x278, 1); step(1); CHECK(size() == 0.f && !g_fx_ended); W32(BURST + 0x278, 0); step(1); CHECK(size() == 1.f);
        g_off_stage = true; step(1); CHECK(size() == 0.f); g_off_stage = false; step(1); CHECK(size() == 1.f);
        W32(FREC + 0x34, 0); W32(BURST + 0x278, 1); step(1); CHECK(size() == -1.f); W32(FREC + 0x34, 2); W32(BURST + 0x278, 0);      // (another effect has the place by now)
        W32(STATUS + 8, 10000); step(1); CHECK(g_fx_ended == LIGHT && !R32_(EX + 0x6C)); g_fx_ended = 0; step(1); CHECK(!g_fx_ended);
        // feathers: in EX Mode one of the form's two effects, in turn, each time the battle clock passes a multiple of the third number
        CHECK(dissidia_nt_form_token(36, "formfeathers", "9811,9812,9813,9814,75")); W32(STATUS + 8, 0); g_fx_started.clear();
        W32(A + 0x390, BURST + 0x400); W32(BURST + 0x45C, 0x1234);
        put(A + 0x80, 3.f); put(A + 0x84, 1.f); put(A + 0x88, -2.f); put(A + 0x90, 1.f); put(A + 0x98, 0.f);
        now = 7500.f - 2.f; step(1); g_fx_started.clear();
        for (int i = 0; i < 150; i++) step(1);
        CHECK(g_fx_started == (std::vector<uint32_t>{9814, 9813, 9814, 9813})); g_fx_started.clear();
        stands = true; step(1); CHECK(g_fx_started.empty()); stands = false;
        {   // where he is, turned as he is
            float v[5]; std::memcpy(v, R(0x09553000u), sizeof v);
            CHECK(v[0] == 3.f && v[1] == 1.f && v[2] == -2.f && v[3] == 0.f && std::fabs(v[4] - 1.5708f) < 1e-3f && (R32_(0x09553000u + 0xDC) & 0x1Cu) == 0xCu);
        }
        g_off_stage = true; now = 7875.f; step(1); CHECK(g_fx_started.empty()); g_off_stage = false;
        now = 7950.f; step(0); now = 8025.f; step(0); CHECK(g_fx_started == (std::vector<uint32_t>{9812})); g_fx_started.clear();       // (the step of a change has no clock of its own)
        *R(A + 0x5B2) = 0; W32(STATUS + 8, 0); step(1); CHECK(shown(70) == 1 && shown(73) == 0);
        *R(A + 0x542) = 1; W32(STATUS + 8, 0); for (int i = 0; i < 50; i++) step(1);
        CHECK(!lost() && shown(70) == 0 && shown(73) == 0);     // (an assist)

        // 36 knows a ground bravery and a ground HP attack of form 0, one of each of form 1 and a follow-up of form 1; his first page has the like's numbers
        W32(0x089D7290u, 0x09550000u); W32(0x089D7294u, 0x09550010u); W32(0x09550008u, 5);
        const uint8_t kind[5][3] = {{0, 0, 1}, {1, 0, 1}, {0, 1, 2}, {1, 0, 2}, {0, 2, 2}};
        std::vector<uint8_t> save(0x778, 0xFF);
        for (uint32_t i = 0; i < 5; i++) {
            const uint32_t a = 0x09550010u + 0x28 * i;
            *R(a) = static_cast<uint8_t>(i); *R(a + 1) = 36; *R(a + 0x16) = kind[i][0]; *R(a + 0x17) = kind[i][1]; *R(a + 0x1E) = kind[i][2];
            uint8_t* known = save.data() + 0x10 + 0x3DE + 6 * i; known[0] = static_cast<uint8_t>(4 - i); known[1] = 36;
        }
        save[0x10] = 0; save[0x11] = 2;                         // (2 belongs to form 1)
        dissidia_nt_form_sets(g_ram.data(), save.data(), 36);
        const uint8_t* p0 = save.data() + 0x10; const uint8_t* p1 = p0 + 0x1E;
        CHECK(p0[0] == 0 && p0[1] == 0xFF && p0[6] == 0xFF);    // what he wears stays, nothing is added
        CHECK(p1[3] == 2 && p1[6] == 3 && std::count(p1, p1 + 0x1E, 0xFF) == 0x1C && save[0x10 + 0x3C] == 0xFF);
        const std::vector<uint8_t> once = save; dissidia_nt_form_sets(g_ram.data(), save.data(), 36); CHECK(once == save);
        dissidia_nt_form_sets(g_ram.data(), save.data(), 9); CHECK(once == save);
    }
    {   // noburst=1: an HP hit in EX Mode offers 36 no EX Burst, everybody else has his
        constexpr uint32_t CTL = 0x09600000u, A = 0x09610000u, INFO = 0x09620000u;
        W32(CTL, A); W32(A + ACTOR_INFO, INFO);
        Entry her; her.charId = 36; her.no_burst = true; g_entries.push_back(her);
        g_orig_exmgr = [](uint8_t*, recomp_context*) { g_chance = *R(0x09610000u + 0x5B2u); };
        for (int cid : {36, 34, 9}) {
            *R(INFO + 6) = static_cast<uint8_t>(cid); *R(A + 0x5B2) = 0x14;
            recomp_context ctx{}; ctx.r[4] = CTL; noburst_hook(g_ram.data(), &ctx);
            CHECK(g_chance == (cid == 36 ? 0x04 : 0x14));
        }
        g_entries.pop_back();
    }
    std::printf("ok test_roster_hooks\n");
    return 0;
}
