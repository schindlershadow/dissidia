// games/dissidia/runtime/music_picker.cpp — the menu's music picker (MENU overlay) with more than 128 tracks, and music a player does not have.
//
// The picker object: +260 row under the cursor, +300 rows, +308 128 x table row pointer, +820 128 x name, +1332 chosen id. It sits inside a bigger object, so the
// lists cannot grow. Everything that reads them goes through the four functions here, which take the full list from the game's music table instead
// (docs/audio.md "Extra BGM tracks"; room for 256 rows). No state of our own.
#include "hle/psp_hle.h"
#include "recomp.h"

#include <cstdio>
#include <vector>

FuncPtr dissidia_ovl_menu_lookup(uint32_t vaddr);
FuncPtr dissidia_ovl_battle_lookup(uint32_t vaddr);
FuncPtr dissidia_ovl_extra_lookup(uint32_t vaddr);

namespace {

constexpr uint32_t ENTER = 0x08A55ACCu, NAME = 0x08A55C84u, PICK = 0x08A55C60u;   // (list, chosen id); show the row's name; take the row
constexpr uint32_t SHOW = 0x08A551FCu, ROW_NAME = 0x0889F434u;                       // (list, row): scroll there; (music manager, table row) -> name
constexpr uint32_t MANAGER = 0x089D6C30u, UNLOCKS = 0x089D726Cu;                     // pointers to the music manager and the save's unlock bits
constexpr uint32_t ROW = 44, SLOTS = 128;
FuncPtr g_name = nullptr, g_row_name = nullptr;

template <class T> T rd(uint8_t* m, uint32_t a) { return psp_mem_read<T>(m, a); }
void put(uint8_t* m, uint32_t a, uint32_t v) { MEM_W_WRITE(m, a, v); }
uint32_t overlay(uint8_t* m) { return rd<uint32_t>(m, 0x089DD4C0u); }   // 1 battle, 2 menu, 3 extra: other code lies at the same addresses
bool menu(uint8_t* m) { return overlay(m) == 2u; }
void other(uint32_t a, uint8_t* m, recomp_context* c) { if (FuncPtr f = overlay(m) == 3u ? dissidia_ovl_extra_lookup(a) : dissidia_ovl_battle_lookup(a)) f(m, c); }

// The table rows the picker lists (FUN_08A55D54): in the picker, no DLC row, every unlock condition met
std::vector<uint32_t> rows(uint8_t* m) {
    std::vector<uint32_t> out;
    const uint32_t mgr = rd<uint32_t>(m, MANAGER), n = rd<uint32_t>(m, rd<uint32_t>(m, mgr + 4) + 8), base = rd<uint32_t>(m, mgr + 8), bits = rd<uint32_t>(m, UNLOCKS);
    for (uint32_t i = 0; i < n && i < 256; i++) {
        const uint32_t row = base + i * ROW;
        const uint8_t flags = rd<uint8_t>(m, row + 12);
        bool on = (flags & 3) && !(flags & 4);
        for (uint32_t k = 0; on && k < 4; k++) if (const int16_t u = rd<int16_t>(m, row + 4 + 2 * k); u != -1) on = rd<uint32_t>(m, bits + (uint32_t(int32_t(u)) >> 5) * 4) >> (u & 31) & 1;
        if (on) out.push_back(row);
    }
    return out;
}
uint32_t under_cursor(uint8_t* m, uint32_t list) {
    const std::vector<uint32_t> r = rows(m);
    const uint32_t i = rd<uint32_t>(m, list + 260);
    return i < r.size() ? r[i] : 0;
}

void enter(uint8_t* m, recomp_context* c) {
    if (!menu(m)) return other(ENTER, m, c);
    const uint32_t list = uint32_t(c->r[4]);
    const int32_t id = int16_t(c->r[5]);
    const std::vector<uint32_t> r = rows(m);
    uint32_t at = 0;
    for (uint32_t i = 0; i < r.size(); i++) if (rd<int16_t>(m, r[i]) == id) at = i;
    put(m, list + 1332, uint32_t(id));
    put(m, list + 300, uint32_t(r.size()));
    c->r[5] = int32_t(at);
    if (FuncPtr f = dissidia_ovl_menu_lookup(SHOW)) f(m, c);
}

void name(uint8_t* m, recomp_context* c) {
    if (!menu(m)) return other(NAME, m, c);
    const uint32_t list = uint32_t(c->r[4]), at = rd<uint32_t>(m, list + 260), row = under_cursor(m, list), mgr = rd<uint32_t>(m, MANAGER);
    recomp_context in = *c;
    if (row) { in.r[4] = int32_t(mgr); in.r[5] = int32_t((row - rd<uint32_t>(m, mgr + 8)) / ROW); g_row_name(m, &in); }
    put(m, list + 820 + 4 * (SLOTS - 1), row ? uint32_t(in.r[2]) : 0u);   // the game's function reads the name through the cursor: point it at the last slot
    put(m, list + 260, SLOTS - 1);
    g_name(m, c);
    put(m, list + 260, at);
}

void pick(uint8_t* m, recomp_context* c) {
    if (!menu(m)) return other(PICK, m, c);
    const uint32_t list = uint32_t(c->r[4]), row = under_cursor(m, list);
    put(m, list + 1332, uint32_t(row ? rd<int16_t>(m, row) : -1));
}

}  // namespace

// The id to play for `id`: a track only the other player has (NT music: ids from 131) would be silence, so one of this disc's battle tracks plays.
uint32_t dissidia_music_known(uint8_t* m, uint32_t id) {
    if (id < 131u || id >= 0x7FFFu) return id;   // (0x7FFF and up: the game's "random" and "none")
    const uint32_t mgr = rd<uint32_t>(m, MANAGER);
    if (!mgr) return id;
    const uint32_t n = rd<uint32_t>(m, rd<uint32_t>(m, mgr + 4) + 8), base = rd<uint32_t>(m, mgr + 8);
    std::vector<uint32_t> battle;
    for (uint32_t i = 0; i < n && i < 4096; i++) {
        const uint32_t row = base + i * ROW, rid = uint32_t(rd<int16_t>(m, row));
        if (rid == id) return id;
        if (rid < 131u && rd<int8_t>(m, row + 14) == 1 && rd<uint8_t>(m, row + 28)) battle.push_back(rid);
    }
    return battle.empty() ? id : battle[id % battle.size()];
}

void dissidia_music_picker_install() {
    g_name = dissidia_ovl_menu_lookup(NAME);
    g_row_name = psp_dispatch_probe_lookup(ROW_NAME);
    if (!g_name || !g_row_name || !dissidia_ovl_menu_lookup(ENTER) || !dissidia_ovl_menu_lookup(PICK)) { std::fprintf(stderr, "[MUSIC] picker functions not found: at most 128 tracks in the list\n"); return; }
    psp_dispatch_register(ENTER, enter);
    psp_dispatch_register(NAME, name);
    psp_dispatch_register(PICK, pick);
}
