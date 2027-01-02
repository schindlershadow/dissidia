// games/dissidia/runtime/nt_form.cpp - 012's own second form (Cecil, Lightning) for added fighters (docs/roster.md "Forms").
//
// roster.txt tokens of a package:
//   form=KEY,RECORD[,NAME:NAME..]  KEY ex: R + Square in EX Mode, always: L + R. RECORD: a 'jobp' record (system.bin, 0x70 bytes) in hex. Its number and
//                                  the bits of KEY are set here, in it and in his chrp row, so a package need not know who else is installed.
//                                  The names stand over the pages of Customization.
//   formdrain=PERMILLE1,PERMILLE2,TICKS,AFTER   in form 1 he loses that share of his most HP every TICKS of battle time, the second one after AFTER
//   formparts=BONE:..,BONE:..[,BONE:..]   draw bones shown in form 1 only, and hidden in form 1 ('-' = none); the third list takes the first one's place in EX Mode
//   formfeathers=ID,ID,ID,ID,TICKS   in EX Mode an effect of his bank is set down where he is every TICKS of battle time: the first two in turn in form 0, the others in form 1
//
// The lights that 012 starts with EX Mode (records of his bank with +0x34 = 2) follow the fighter: unseen in an EX Burst and off the stage, and over when he is beaten.
// Nothing here keeps state of its own: the clock of the drain lies in the fighter, where a rollback has it.
#include "nt_form.h"
#include "dmath.h"
#include "gw.h"
#include "hle/psp_hle.h"
#include "psp_env_hot.h"
#include "psp_game_module.h"
#include "psp_memory.h"
#include "psp_runtime.h"
#include "recomp.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <vector>

extern FuncPtr dissidia_ovl_battle_lookup(uint32_t vaddr);
extern FuncPtr dissidia_ovl_menu_lookup(uint32_t vaddr);
extern FuncPtr dissidia_ovl_extra_lookup(uint32_t vaddr);

bool dissidia_tagteam_off_stage(uint32_t a);      // tagteam.cpp

namespace {
constexpr uint32_t JOBP_LOAD = 0x088C1B9Cu, JOBP_MANAGER = 0x089D7438u, JOBP_SET = 0x088C1B48u;   // EBOOT: a0 = the table, a1 = its size; copied to a buffer of 10 records
constexpr uint32_t JOB = 0x70u, JOB_FORMS = 2u, JOB_START = 3u, JOB_LR = 6u, JOB_FORM = 0x10u, JOB_FORM_SIZE = 0x20u, JOB_NAME = 8u;
constexpr uint32_t CHRP_FIND = 0x088B70C8u, CHRP = 0x90u, CHRP_JOB = 8u, CHRP_MASK = 0xCu, MASK_SQUARE = 8u, MASK_EX = 2u;      // EBOOT: a0 = charId -> his row
constexpr uint32_t TEXT = 0x0887B3ECu, TEXT_LITERAL = 0x0887D868u, TEXT_MANAGER = 0x089D6998u, TEXT_MARK = 0x7C00u;   // EBOOT: a3 = text number; ours: mark + 4 * charId + form
constexpr uint32_t UPDATE = 0x08833910u;         // EBOOT: one step of a fighter: his motion and its timelines' events (a0 = actor)
constexpr uint32_t REGEN = 0x08AEFBD8u;          // battle overlay: the HP that EX Mode gives back (a1 -> the actor)
constexpr uint32_t OVL_BASE = 0x089DD4C0u, BATTLE_SCENE = 0x089D6A10u, SCENE_TIME = 0x60u;       // the time stands in a pause and in an EX Burst
constexpr uint32_t ACT_MODEL = 0x394u, ACT_STATUS = 0x52Cu, ACT_MODULE = 0x534u, ACT_KIND = 0x542u, ACT_CHRP = 0x5A4u, ACT_JOB = 0xD5Cu, ACT_FORM = 0xD60u;
constexpr uint32_t ACT_SEEN = 0xD61u, SINCE = 0x308u, CLOCK = 0x30Cu;      // ours, in bytes retail leaves free: his form in the last step + 1; in the module: the battle time of his change, of the last step
constexpr uint32_t ACT_EX = 0x5B2u, EX_ON = 4u, EX = 0x784u, EX_STATE = 4u, EX_SHOWN = 3u, EX_LIGHTS = 0x2Cu, EX_COUNT = 0x6Cu, EX_MOST = 16u;   // in the fighter: what belongs to his EX Mode (FUN_08ACA4D8)
constexpr uint32_t FX_START = 0x088A9DE8u, FX_END = 0x088A6AA4u, FX_RECORD = 0xC0u, FX_NODE = 0xD0u, FX_FLAGS = 0xDCu, FX_PLACED = 4u, FX_TURNED = 8u, FX_SCALED = 0x10u, FX_SCALE = 0x18u, REC_EX = 0x34u, ACT_NODE = 0x4C8u;   // EBOOT: a0 = his bank, a1 = the record's number; a0 = a running effect
constexpr uint32_t ACT_POS = 0x80u, ACT_FACING = 0x90u;
constexpr uint32_t BURST = 0x08A405E0u, BURST_ON = 0x278u;
constexpr uint32_t SETS = 0x10u, SET_SIZE = 0xC6u, SET_COUNT = 5u, PAGE = 0x1Eu, SLOTS = 12u, LEARNED = 0x10u + 0x3DEu, LEARNED_ROWS = 150u;
constexpr uint32_t ABLT_TABLE = 0x089D7290u, ABLT_ROWS = 0x089D7294u, ABLT = 0x28u;

struct Form { bool has = false, always = false; uint8_t job[JOB] = {}; std::vector<std::string> names; int drain[4] = {0, 0, 0, 0}; int feathers[5] = {0, 0, 0, 0, 0}; std::vector<int> shown, hidden, glow; };
std::map<int, Form> g_forms;                     // by charId, from roster.txt
FuncPtr g_job_load = nullptr, g_job_set = nullptr, g_chrp = nullptr, g_text = nullptr, g_literal = nullptr, g_update = nullptr, g_regen = nullptr, g_fx_end = nullptr, g_fx_start = nullptr;
bool g_log = false;
uint32_t g_name = 0;                             // guest memory for a page's name

bool ok(uint32_t a, uint32_t n) { return psp_guest_ok(a) && psp_guest_ok(a + n - 1u); }
template <class T> T rd(const uint8_t* r, uint32_t a) { T v; std::memcpy(&v, r + psp_off(a), sizeof v); return v; }
template <class T> void wr(uint8_t* r, uint32_t a, T v) { gw_memcpy(r, r + psp_off(a), &v, sizeof v); }
const Form* form_of(int charId) { const auto f = g_forms.find(charId); return f == g_forms.end() ? nullptr : &f->second; }
const Form* form_of_actor(const uint8_t* r, uint32_t actor, int most_kind = 0) {       // (kind 0: a fighter, 1: an assist)
    if (!ok(actor, 0x12D0u) || r[psp_off(actor + ACT_KIND)] > most_kind) return nullptr;
    const uint32_t row = rd<uint32_t>(r, actor + ACT_CHRP);
    return ok(row, CHRP) ? form_of(r[psp_off(row)]) : nullptr;
}

// The game's buffer is as large as its ten records. A longer table goes into a block of our own: the game's records as they are, then the packages' with their charIds as numbers
// (the lookup wants ascending numbers and takes the count from the table).
void job_load_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t table = static_cast<uint32_t>(ctx->r[4]), size = static_cast<uint32_t>(ctx->r[5]), manager = rd<uint32_t>(r, JOBP_MANAGER);
    const uint32_t n = ok(table, 8u) ? rd<uint32_t>(r, table + 4u) : 0u;
    std::vector<int> more;
    for (const auto& f : g_forms) if (f.second.has) more.push_back(f.first);
    if (!ok(manager, 4u) || rd<uint32_t>(r, manager) || n > 64u || size < 8u + JOB * n || !ok(table, size) || (more.empty() && n <= 10u)) { g_job_load(r, ctx); return; }
    const uint32_t count = n + static_cast<uint32_t>(more.size()), block = psp_kmem_bump_alloc_named((8u + JOB * count + 0xFFu) & ~0xFFu, "ROSTER_JOBP");
    if (!block) { std::fprintf(stderr, "[ROSTER] forms: no memory for the table, the added fighters have none\n"); g_forms.clear(); g_job_load(r, ctx); return; }
    gw_memcpy(r, r + psp_off(block), r + psp_off(table), 8u + JOB * n);
    wr<uint32_t>(r, block + 4u, count);
    for (size_t i = 0; i < more.size(); i++) {
        uint8_t job[JOB];
        const Form& f = g_forms[more[i]];
        std::memcpy(job, f.job, JOB);
        job[0] = static_cast<uint8_t>(more[i]);
        for (uint32_t k = 0; k < job[JOB_FORMS] && k < f.names.size(); k++) { const uint16_t id = static_cast<uint16_t>(TEXT_MARK + 4u * static_cast<uint32_t>(more[i]) + k); std::memcpy(job + JOB_FORM + JOB_FORM_SIZE * k + JOB_NAME, &id, 2); }
        gw_memcpy(r, r + psp_off(block + 8u + JOB * (n + static_cast<uint32_t>(i))), job, JOB);
        std::fprintf(stderr, "[ROSTER] charId %d: %d forms, %s\n", more[i], job[JOB_FORMS], f.always ? "L + R" : "R + Square in EX Mode");
    }
    g_name = psp_kmem_bump_alloc_named(0x100u, "ROSTER_FORM_NAME");
    ctx->r[4] = static_cast<int32_t>(manager); ctx->r[5] = static_cast<int32_t>(block);
    g_job_set(r, ctx);
}

// The row is made ready where it is looked up: the table comes from the merged main.bin or from another player's, and both load it anew.
void chrp_hook(uint8_t* r, recomp_context* ctx) {
    const Form* f = form_of(static_cast<uint8_t>(ctx->r[4]));
    const int charId = static_cast<uint8_t>(ctx->r[4]);
    g_chrp(r, ctx);
    const uint32_t row = static_cast<uint32_t>(ctx->r[2]);
    if (!f || !f->has || !ok(row, CHRP) || r[psp_off(row)] != charId || r[psp_off(row + CHRP_JOB)] == charId) return;
    const uint32_t mask = rd<uint32_t>(r, row + CHRP_MASK) & ~(MASK_SQUARE | MASK_EX);
    wr<uint8_t>(r, row + CHRP_JOB, static_cast<uint8_t>(charId));
    wr<uint32_t>(r, row + CHRP_MASK, f->always ? mask : mask | MASK_SQUARE | MASK_EX);
}

void text_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t id = static_cast<uint32_t>(ctx->r[7]), what = id - TEXT_MARK;
    const Form* f = id >= TEXT_MARK && what < 0x400u && g_name ? form_of(static_cast<int>(what / 4u)) : nullptr;
    if (!f || what % 4u >= f->names.size()) { g_text(r, ctx); return; }
    if (!rd<uint32_t>(r, static_cast<uint32_t>(ctx->r[4]))) { ctx->r[2] = 0; return; }
    const std::string& s = f->names[what % 4u];
    uint16_t out[32] = {};
    for (size_t i = 0; i < s.size() && i < 31u; i++) out[i] = static_cast<uint8_t>(s[i]);
    gw_memcpy(r, r + psp_off(g_name), out, sizeof out);
    ctx->r[4] = rd<int32_t>(r, TEXT_MANAGER); ctx->r[5] = ctx->r[6]; ctx->r[6] = static_cast<int32_t>(g_name); ctx->r[7] = -1;
    ctx->r[8] = ctx->r[9] = ctx->r[10] = ctx->r[11] = 0;
    g_literal(r, ctx);
}

// FUN_0886CB64's row of a draw bone: his own, else a free one (a bone without one is always drawn)
uint32_t part_row(uint8_t* r, uint32_t model, int bone) {
    const uint32_t table = rd<uint32_t>(r, model + 0x10Cu), n = r[psp_off(model + 0x8Eu)];
    if (!n || !ok(table, 3u * n)) return 0;
    for (int want : {bone, 0xFF})
        for (uint32_t i = 0; i < n; i++) if (r[psp_off(table + 3u * i)] == want) { if (want != bone) { const uint8_t row[3] = {static_cast<uint8_t>(bone), 1, 0xFF}; gw_memcpy(r, r + psp_off(table + 3u * i), row, 3); } return table + 3u * i; }
    return 0;
}
void part(uint8_t* r, uint32_t model, int bone, bool shown) {
    const uint32_t row = part_row(r, model, bone);
    if (!row || (r[psp_off(row + 1u)] != 0) == shown) return;            // (one that fades in is left to the game)
    const uint8_t v[2] = {static_cast<uint8_t>(shown), static_cast<uint8_t>(shown ? 0xFF : 0)};
    gw_memcpy(r, r + psp_off(row + 1u), v, 2);
    if (g_log) std::fprintf(stderr, "[NTFORM] model %08X: part of bone %d %s\n", model, bone, shown ? "shown" : "hidden");
}

// How much the ticks (from, to] since his change cost him, of `most` HP
int drain_of(const int* d, float from, float to, int most) {
    int all = 0;
    for (int k = static_cast<int>(from / static_cast<float>(d[2])) + 1, n = 0; static_cast<float>(k) * static_cast<float>(d[2]) <= to && n < 64; k++, n++)
        all += std::max(1, static_cast<int>(static_cast<int64_t>(most) * (k * d[2] <= d[3] ? d[0] : d[1]) / 1000));
    return all;
}

bool beaten(const uint8_t* r, uint32_t a) {
    const uint32_t st = rd<uint32_t>(r, a + ACT_STATUS);
    return ok(st, 0x10u) && rd<int32_t>(r, st + 8u) >= rd<int32_t>(r, st + 0xCu);
}

// (the game's own list is only good while EX Mode is on, and a place in it may have gone to another effect)
void ex_lights(uint8_t* r, const recomp_context* ctx, uint32_t a) {
    const uint32_t n = rd<uint32_t>(r, a + EX + EX_COUNT), burst = rd<uint32_t>(r, BURST);
    if (!n || n > EX_MOST) return;
    const bool over = beaten(r, a);
    const float scale = (ok(burst, BURST_ON + 4u) && rd<uint32_t>(r, burst + BURST_ON)) || dissidia_tagteam_off_stage(a) ? 0.f : 1.f;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t h = rd<uint32_t>(r, a + EX + EX_LIGHTS + 4u * i), rec = ok(h, FX_FLAGS + 4u) ? rd<uint32_t>(r, h + FX_RECORD) : 0u;
        if (!ok(rec, REC_EX + 4u) || rd<uint32_t>(r, rec + REC_EX) != 2u || rd<uint32_t>(r, h + FX_NODE) != a + ACT_NODE) continue;
        if (over) { recomp_context c = *ctx; c.r[4] = static_cast<int32_t>(h); g_fx_end(r, &c); continue; }
        const uint32_t flags = rd<uint32_t>(r, h + FX_FLAGS);
        if (rd<float>(r, h + FX_SCALE) == scale) continue;          // (1 from the start; the flag only says that it is new)
        for (uint32_t k = 0; k < 3; k++) wr<float>(r, h + FX_SCALE + 4u * k, scale);
        wr<uint32_t>(r, h + FX_FLAGS, flags | FX_SCALED);
    }
    if (over) wr<uint32_t>(r, a + EX + EX_COUNT, 0u);
}

void update_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t a = static_cast<uint32_t>(ctx->r[4]);
    g_update(r, ctx);
    const Form* f = form_of_actor(r, a, 1);
    if (!f) return;
    const uint32_t scene = rd<uint32_t>(r, BATTLE_SCENE), module = rd<uint32_t>(r, a + ACT_MODULE), model = rd<uint32_t>(r, a + ACT_MODEL);
    if (r[psp_off(a + ACT_KIND)]) {                  // an assist has no second form
        if (ok(model, 0x110u)) for (const auto* l : {&f->shown, &f->glow}) for (int b : *l) part(r, model, b, false);
        return;
    }
    if (!ok(scene, 0x70u) || !ok(module, 0x310u) || !rd<uint32_t>(r, a + ACT_JOB)) return;
    const int form = r[psp_off(a + ACT_FORM)], seen = r[psp_off(a + ACT_SEEN)] - 1;
    const float now = rd<float>(r, scene + SCENE_TIME), since = rd<float>(r, module + SINCE), last = rd<float>(r, module + CLOCK);
    const bool change = form != seen, ex = r[psp_off(a + ACT_EX)] & EX_ON, glow = ex && !f->glow.empty() && rd<uint32_t>(r, a + EX + EX_STATE) >= EX_SHOWN;
    if (ex) ex_lights(r, ctx, a);
    if (ok(model, 0x110u)) {
        for (int b : f->shown) part(r, model, b, form == 1 && !glow);
        for (int b : f->glow) part(r, model, b, form == 1 && glow);
        if (form == 1 || (change && seen == 1)) for (int b : f->hidden) part(r, model, b, form != 1);      // in form 0 his timelines have the say again
    }
    if (change || !(since <= last && last <= now)) {      // (a clock of the battle before)
        if (g_log && change) std::fprintf(stderr, "[NTFORM] actor %08X: form %d at battle time %.0f\n", a, form, now);
        wr<uint8_t>(r, a + ACT_SEEN, static_cast<uint8_t>(form + 1));
        wr<float>(r, module + SINCE, now); wr<float>(r, module + CLOCK, now);
        return;
    }
    if (last == now) return;
    wr<float>(r, module + CLOCK, now);
    const uint32_t st = rd<uint32_t>(r, a + ACT_STATUS);
    if (const int every = f->feathers[4], turn = every ? static_cast<int>(now) / every : 0; every && turn != static_cast<int>(last) / every && form <= 1 && ex && rd<uint32_t>(r, a + EX + EX_STATE) >= EX_SHOWN && !beaten(r, a) && !dissidia_tagteam_off_stage(a))
        if (const uint32_t ms = rd<uint32_t>(r, a + 0x390u); ok(ms, 0x60u)) {
            recomp_context c = *ctx;
            c.r[4] = rd<int32_t>(r, ms + 0x5Cu); c.r[5] = f->feathers[2 * form + (turn & 1)]; c.r[6] = c.r[7] = c.r[8] = 0;
            g_fx_start(r, &c);
            const uint32_t h = static_cast<uint32_t>(c.r[2]);
            if (h && ok(h, FX_FLAGS + 4u)) {               // where he is, upright, turned as he is
                for (uint32_t k = 0; k < 3; k++) wr<float>(r, h + 4u * k, rd<float>(r, a + ACT_POS + 4u * k));
                wr<float>(r, h + 0x10u, dm::atan2f_(rd<float>(r, a + ACT_FACING), rd<float>(r, a + ACT_FACING + 8u)));
                wr<uint32_t>(r, h + FX_FLAGS, rd<uint32_t>(r, h + FX_FLAGS) | FX_PLACED | FX_TURNED);
            }
            if (g_log) std::fprintf(stderr, "[NTFORM] actor %08X: feathers %d at battle time %.0f: %s\n", a, f->feathers[2 * form + (turn & 1)], now, h ? "set down" : "NOT started");
        }
    if (form != 1 || !f->drain[2] || !ok(st, 0x2Cu)) return;
    const int most = rd<int32_t>(r, st + 0xCu), lost = rd<int32_t>(r, st + 8u), take = std::min(drain_of(f->drain, last - since, now - since, most), most - lost - 1);
    if (take <= 0) return;
    wr<int32_t>(r, st + 8u, lost + take);
    if (g_log) std::fprintf(stderr, "[NTFORM] actor %08X: %d HP at tick %.0f of form 1, battle time %.0f, %d of %d left\n", a, -take, now - since, now, most - lost - take, most);
}

void regen_hook(uint8_t* r, recomp_context* ctx) {
    if (const uint32_t id = rd<uint32_t>(r, OVL_BASE); id != 1u) {       // another overlay's function at this address
        if (FuncPtr f = id == 2u ? dissidia_ovl_menu_lookup(REGEN) : dissidia_ovl_extra_lookup(REGEN)) f(r, ctx);
        return;
    }
    const uint32_t who = static_cast<uint32_t>(ctx->r[5]), a = ok(who, 4u) ? rd<uint32_t>(r, who) : 0u;
    const Form* f = form_of_actor(r, a);
    if (f && f->drain[2] && rd<uint32_t>(r, a + ACT_JOB) && r[psp_off(a + ACT_FORM)] == 1) return;
    g_regen(r, ctx);
}

bool bones(const std::string& s, std::vector<int>* out) {
    out->clear();
    if (s == "-") return true;
    std::stringstream in(s); std::string x;
    while (std::getline(in, x, ':')) {
        char* end = nullptr; const long v = std::strtol(x.c_str(), &end, 10);
        if (x.empty() || *end || v < 0 || v > 254) return false;
        out->push_back(static_cast<int>(v));
    }
    return !out->empty();
}
}  // namespace

bool dissidia_nt_form_token(int charId, const std::string& key, const std::string& value) {
    if (key != "form" && key != "formdrain" && key != "formparts" && key != "formfeathers") return false;
    std::vector<std::string> v; std::stringstream in(value); std::string x;
    while (std::getline(in, x, ',')) v.push_back(x);
    Form f; if (const Form* had = form_of(charId)) f = *had;
    bool good = false;
    if (key == "form" && (v.size() == 2 || v.size() == 3) && (v[0] == "ex" || v[0] == "always") && v[1].size() == 2u * JOB && v[1].find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) {
        for (uint32_t i = 0; i < JOB; i++) f.job[i] = static_cast<uint8_t>(std::strtoul(v[1].substr(2u * i, 2).c_str(), nullptr, 16));
        f.has = true; f.always = v[0] == "always"; f.names.clear();
        if (f.always) f.job[JOB_LR] = 1; else if (f.job[JOB_LR] == 1) f.job[JOB_LR] = 0;
        if (v.size() == 3) { std::stringstream n(v[2]); while (std::getline(n, x, ':')) { std::replace(x.begin(), x.end(), '_', ' '); f.names.push_back(x); } }
        good = f.job[JOB_FORMS] >= 2 && f.job[JOB_FORMS] <= 3 && f.job[JOB_START] < f.job[JOB_FORMS];
    } else if (key == "formdrain") {
        char tail = 0; int* d = f.drain;
        good = std::sscanf(value.c_str(), "%d,%d,%d,%d%c", &d[0], &d[1], &d[2], &d[3], &tail) == 4 && d[0] >= 0 && d[0] <= 1000 && d[1] >= 0 && d[1] <= 1000 && d[2] >= 1 && d[2] <= 36000 && d[3] >= 0 && d[3] <= 360000;
    } else if (key == "formfeathers") {
        char tail = 0; int* d = f.feathers;
        good = std::sscanf(value.c_str(), "%d,%d,%d,%d,%d%c", &d[0], &d[1], &d[2], &d[3], &d[4], &tail) == 5 && *std::min_element(d, d + 4) > 0 && d[4] >= 30 && d[4] <= 36000;
    } else if (key == "formparts") {
        f.glow.clear();
        good = (v.size() == 2 || (v.size() == 3 && bones(v[2], &f.glow))) && bones(v[0], &f.shown) && bones(v[1], &f.hidden);
    }
    if (good) g_forms[charId] = f;
    else std::fprintf(stderr, "[ROSTER] charId %d: bad %s=%s (want form=ex|always,224 hex digits[,NAME:NAME], formdrain=PERMILLE,PERMILLE,TICKS,AFTER, formparts=BONE[:BONE]|-,BONE[:BONE]|-[,BONE[:BONE]], formfeathers=ID,ID,ID,ID,TICKS), ignored\n", charId, key.c_str(), value.c_str());
    return true;
}

// His record: a form's page without a main attack is filled with the first attack he knows of each kind (bravery, HP; ground, air) that belongs to the form. Made from his like's it has
// no second page, and without one there is nothing to change to (the game skips an empty form).
void dissidia_nt_form_sets(uint8_t* r, uint8_t* rec, int charId) {
    const Form* f = form_of(charId);
    if (!f || !f->has) return;
    const uint32_t table = rd<uint32_t>(r, ABLT_TABLE), rows = rd<uint32_t>(r, ABLT_ROWS), n = ok(table, 12u) ? rd<uint32_t>(r, table + 8u) : 0u;
    if (!n || n > 0x1000u || !ok(rows, ABLT * n)) return;
    const auto row_of = [&](uint8_t low) -> const uint8_t* {
        for (uint32_t i = 0; i < n; i++) if (const uint8_t* a = r + psp_off(rows + ABLT * i); a[0] == low && a[1] == charId) return a;
        return nullptr;
    };
    for (uint32_t s = 0; s < SET_COUNT; s++)
        for (uint32_t page = 0; page < f->job[JOB_FORMS]; page++) {
            if (page && f->job[JOB_FORM + JOB_FORM_SIZE * page + 0xCu]) continue;      // this form fights with the first one's set
            uint8_t* slots = rec + SETS + SET_SIZE * s + PAGE * page;
            for (uint32_t i = 0; i < SLOTS; i++) if (const uint8_t* a = slots[i] == 0xFF ? nullptr : row_of(slots[i]); a && !(a[0x1E] >> page & 1)) slots[i] = 0xFF;
            if (std::any_of(slots, slots + SLOTS, [](uint8_t x) { return x != 0xFF; })) continue;
            for (uint32_t i = 0; i < LEARNED_ROWS; i++) {
                const uint8_t* known = rec + LEARNED + 6u * i;
                const uint8_t* a = known[1] == charId ? row_of(known[0]) : nullptr;
                if (!a || a[0x16] > 1 || a[0x17] > 1 || !(a[0x1E] >> page & 1)) continue;       // (+0x16: 0 bravery, 1 HP; +0x17: 0 ground, 1 air, 2 a follow-up)
                if (uint8_t& slot = slots[6u * a[0x16] + 3u * a[0x17]]; slot == 0xFF) slot = a[0];
            }
        }
}

void dissidia_nt_form_install() {
    if (g_forms.empty()) return;
    g_log = ENV_HOT("PSPRECOMP_NT_LOG") != nullptr;
    struct { FuncPtr* f; uint32_t at; FuncPtr hook; } all[] = {{&g_job_load, JOBP_LOAD, job_load_hook}, {&g_job_set, JOBP_SET, nullptr}, {&g_chrp, CHRP_FIND, chrp_hook},
        {&g_text, TEXT, text_hook}, {&g_literal, TEXT_LITERAL, nullptr}, {&g_update, UPDATE, update_hook}, {&g_regen, REGEN, regen_hook}, {&g_fx_end, FX_END, nullptr}, {&g_fx_start, FX_START, nullptr}};
    bool have = true;
    for (auto& x : all) have &= (*x.f = x.at == REGEN ? dissidia_ovl_battle_lookup(x.at) : psp_dispatch_probe_lookup(x.at)) != nullptr;
    std::fprintf(stderr, "[ROSTER] forms (form=): %s\n", have ? "on" : "NOT installed, a function is missing");
    if (have) for (auto& x : all) if (x.hook) psp_dispatch_register(x.at, x.hook);
}
