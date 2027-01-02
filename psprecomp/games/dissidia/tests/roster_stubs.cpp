// What roster.cpp calls in the rest of the game module, doing nothing, for the host tests that build roster.cpp alone. Weak: a test may define its own.
#include "ability_merge.h"
#include "extras_merge.h"
#include "menu_layer.h"
#include "nt_form.h"
#include "prompt_glyphs.h"
#include "psp_simd.h"
#include "recomp.h"
#include <cstdlib>
#define ROSTER_STUB __attribute__((weak))
static const int g_stub_env = setenv("PSPRECOMP_ENVONCE_OLD", "1", 1);   // the tests give PSPRECOMP_ROSTER new values as they go
static uint8_t g_stub_lines[PSP_WMAP_PG + (PSP_MAP_SIZE >> 12)];
__thread uint8_t* psp_wmap __attribute__((tls_model("initial-exec"))) = g_stub_lines;
ROSTER_STUB FuncPtr dissidia_ovl_menu_lookup(uint32_t) { return nullptr; }
ROSTER_STUB FuncPtr dissidia_ovl_battle_lookup(uint32_t) { return nullptr; }
ROSTER_STUB FuncPtr dissidia_ovl_extra_lookup(uint32_t) { return nullptr; }
ROSTER_STUB FuncPtr dissidia_nt_burst_hook(uint32_t) { return nullptr; }
ROSTER_STUB bool dissidia_retail_gate() { return false; }
ROSTER_STUB void dissidia_gameplay_mods_note() {}
ROSTER_STUB std::vector<DissidiaFolderAbilities> dissidia_folder_abilities() { return {}; }
ROSTER_STUB void dissidia_net_packs_abilities(std::vector<std::pair<std::string, std::vector<uint16_t>>>*, std::vector<int>*) {}
ROSTER_STUB float dissidia_frame_ticks() { return 2.0f; }   // (a 30 Hz frame)
ROSTER_STUB float dissidia_battle_age() { return 0.0f; }
ROSTER_STUB void dissidia_nt_engine_install() {}
ROSTER_STUB bool dissidia_nt_second_set(const uint8_t*, uint32_t) { return false; }
ROSTER_STUB void dissidia_nt_burst_install() {}
ROSTER_STUB bool dissidia_nt_form_token(int, const std::string&, const std::string&) { return false; }
ROSTER_STUB void dissidia_nt_form_sets(uint8_t*, uint8_t*, int) {}
ROSTER_STUB void dissidia_nt_form_install() {}
ROSTER_STUB bool dissidia_nt_companion_token(const char*) { return true; }
ROSTER_STUB void dissidia_nt_companion_install() {}
ROSTER_STUB float dissidia_own_clock_scale() { return 1.0f; }
ROSTER_STUB bool psp_adhoc_in_session() { return false; }
ROSTER_STUB void psp_func_trace_enable() {}
namespace psp_simd {
ROSTER_STUB int level() { return 0; }
ROSTER_STUB BlendRowFn blend_row_active() { return nullptr; }
}  // namespace psp_simd
namespace dissidia {
ROSTER_STUB const std::vector<ExtraPlan>& extras_plan() { static const std::vector<ExtraPlan> none; return none; }
ROSTER_STUB std::string ExtraPlan::line() const { return {}; }
ROSTER_STUB std::string prompt_text(const std::string& s) { return s; }
ROSTER_STUB MenuLayer::~MenuLayer() {}
ROSTER_STUB void MenuLayer::enlist() {}
ROSTER_STUB bool MenuLayer::gate() { return false; }
ROSTER_STUB void MenuLayer::begin(int) {}
ROSTER_STUB void MenuLayer::publish() {}
ROSTER_STUB float MenuLayer::text(const std::string&, bool, float, float, float, LayerColor, bool) { return 0.f; }
}  // namespace dissidia
int dissidia_tagteam_look_model_id(int, int) { return -1; }
