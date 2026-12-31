// games/dissidia/runtime/nt_colours.cpp: picks an NT outfit's colour in the character selection (nt_colours.h; docs/nt-models.md "Colours").
//
// The LOOK button goes through the colours of a look before it goes on to the next look. The pick is this machine's: the save, replays and
// other players only ever see the look.
#include "nt_colours.h"

#include "hle/psp_hle.h"
#include "menu_layer.h"
#include "psp_settings.h"
#include "psp_tex_pack.h"
#include "recomp.h"
#include "../../../runtime/src/hle/psp_savedata_dialog.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

FuncPtr dissidia_ovl_menu_lookup(uint32_t vaddr);
FuncPtr dissidia_ovl_battle_lookup(uint32_t vaddr);
FuncPtr dissidia_ovl_extra_lookup(uint32_t vaddr);
std::vector<std::string> dissidia_mod_roots();
int dissidia_roster_number(const std::string& code);   // roster.cpp

namespace {

constexpr uint32_t PANEL = 0x08A8183Cu, NEXT_LOOK = 0x08A80304u, LOOK = 0x08A80428u, FIGHTER = 0x08A81188u;   // (panel, fighter or -1): its buttons; (panel, fighter); (panel)
constexpr const char* kKey = "nt_colours_picked";
dissidia::NtColours g_colours;
FuncPtr g_panel = nullptr, g_next_look = nullptr;
dissidia::MenuLayer g_layer("nt_colours", true);

uint32_t rd(uint8_t* m, uint32_t a) { return psp_mem_read<uint32_t>(m, a); }
uint32_t overlay(uint8_t* m) { return rd(m, 0x089DD4C0u); }   // 1 battle, 2 menu, 3 extra: other code lies at the same addresses
void other(uint32_t a, uint8_t* m, recomp_context* c) { if (FuncPtr f = overlay(m) == 3u ? dissidia_ovl_extra_lookup(a) : dissidia_ovl_battle_lookup(a)) f(m, c); }
int ask(uint32_t fn, uint8_t* m, const recomp_context* c, uint32_t a, int b) {
    recomp_context in = *c;
    in.r[4] = int32_t(a); in.r[5] = b;
    FuncPtr f = dissidia_ovl_menu_lookup(fn);
    if (!f) return -1;
    f(m, &in);
    return int(in.r[2]);
}

void next_look(uint8_t* m, recomp_context* c) {
    if (overlay(m) != 2u) return other(NEXT_LOOK, m, c);
    const recomp_context in = *c;
    const uint32_t at = uint32_t(in.r[4]);
    const int fighter = int(in.r[5]), look = ask(LOOK, m, &in, at, fighter), was = g_colours.colour(fighter, look);
    const bool more = g_colours.next(fighter, look);
    if (more || was > 1) {
        psp_texpack_set_stand_ins(g_colours.stand_ins());
        psp_settings_save_value(kKey, g_colours.saved());
    }
    if (!more) g_next_look(m, c);
    if (more || was > 1) c->r[2] = 1;                            // something changed: the game's own sound and redraw
    const int now = ask(LOOK, m, &in, at, fighter);
    std::fprintf(stderr, "[NTCOLOURS] fighter %d: look %d, colour %d\n", fighter, now, g_colours.colour(fighter, now));
}

void label(const dissidia::NtColours::Outfit& o, int now) {   // beside LOOK in the panel of the fighter: rows of faces grow with added fighters
    using dissidia::LayerColor;
    g_layer.begin(std::max(2, psp_sddialog::output_scale()));
    const float x0 = 234.f, y0 = 80.f, step = 30.f, w = 8.f + step * float(o.shades.size());
    g_layer.band(x0, y0, x0 + w, y0 + 25.f, [](float, float) { return LayerColor{16, 18, 48, .78f}; });
    g_layer.text("Colour", true, 6.5f, x0 + 5.f, y0 + 8.5f, LayerColor{255, 255, 255, 1.f});
    float x = x0 + 5.f;
    for (const auto& [colour, shades] : o.shades) {
        const float each = (step - 6.f) / float(std::max<size_t>(1, shades.size()));
        if (colour == now) g_layer.band(x - 1.5f, y0 + 10.5f, x + step - 4.5f, y0 + 22.5f, [](float, float) { return LayerColor{255, 255, 255, 1.f}; });
        for (size_t i = 0; i < shades.size(); i++) {
            const LayerColor c{float(shades[i] >> 16 & 255), float(shades[i] >> 8 & 255), float(shades[i] & 255), 1.f};
            g_layer.band(x + each * float(i), y0 + 12.f, x + each * float(i + 1), y0 + 21.f, [c](float, float) { return c; });
        }
        x += step;
    }
    g_layer.tag("nt_colours");
    ge_draw_set_game_layer_ttl(150);
    g_layer.publish();
}

void panel(uint8_t* m, recomp_context* c) {
    if (overlay(m) != 2u) return other(PANEL, m, c);
    const recomp_context in = *c;
    g_panel(m, c);
    const uint32_t at = uint32_t(in.r[4]);
    if (!(rd(m, rd(m, at + 0x28) + 0x5E8) & 0x40u) || rd(m, at + 0x10)) return;   // the LOOK button is not there now
    const int fighter = int(in.r[5]) == -1 ? ask(FIGHTER, m, &in, at, 0) : int(in.r[5]), look = ask(LOOK, m, &in, at, fighter);
    if (const auto* o = g_colours.outfit(fighter, look)) label(*o, g_colours.colour(fighter, look));
}

}  // namespace

void dissidia_nt_colours_install() {
    for (const std::string& r : dissidia_mod_roots()) if (std::ifstream f(r + "/nt_colours.txt"); f) g_colours.read(f, dissidia_roster_number);
    if (g_colours.outfits.empty()) return;
    g_colours.restore(psp_settings_saved_value(kKey));
    if (const char* e = std::getenv("PSPRECOMP_TEST_NT_COLOURS")) g_colours.restore(e);   // "11 six100_1p1 2,...", as the settings have it
    psp_texpack_set_stand_ins(g_colours.stand_ins());
    g_panel = dissidia_ovl_menu_lookup(PANEL); g_next_look = dissidia_ovl_menu_lookup(NEXT_LOOK);
    if (!g_panel || !g_next_look) { std::fprintf(stderr, "[NTCOLOURS] the character selection was not found: no way to pick a colour\n"); return; }
    psp_dispatch_register(PANEL, panel);
    psp_dispatch_register(NEXT_LOOK, next_look);
    std::fprintf(stderr, "[NTCOLOURS] %zu outfit(s) with more colours\n", g_colours.outfits.size());
}
