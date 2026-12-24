// What the recompiled game provides to psprecomp_core: empty, for test_settings_fg (nothing here is ever run).
#pragma once
#include "hle/psp_hle_imports.h"
#include "recomp.h"

void psp_dispatch_register(uint32_t, FuncPtr) {}
FuncPtr RECOMP_LOOKUP(uint32_t) { return nullptr; }
std::string psp_gen_fingerprint() { return ""; }
void psp_init_data_sections(uint8_t*) {}
extern const RecompNidStub recomp_nid_stubs[] = {{}};
extern const int recomp_nid_stub_count = 0;
FuncPtr ovl_battle_lookup(uint32_t) { return nullptr; }
FuncPtr ovl_menu_lookup(uint32_t) { return nullptr; }
FuncPtr ovl_extra_lookup(uint32_t) { return nullptr; }
void ovl_battle_init_dispatch_table() {}
void ovl_menu_init_dispatch_table() {}
void ovl_extra_init_dispatch_table() {}
FuncPtr supacc_lookup(uint32_t) { return nullptr; }
void supacc_init_dispatch_table() {}
void supacc_init_data_sections(uint8_t*) {}
extern const RecompNidStub supacc_nid_stubs[] = {{}};
extern const int supacc_nid_stub_count = 0;
struct DissidiaXmodSet;
const DissidiaXmodSet* dissidia_xmod_sets(int* n) { *n = 0; return nullptr; }
const uint32_t* dissidia_xmod_functions(int, int* n) { *n = 0; return nullptr; }
const uint32_t* dissidia_xmod_guarded_sites(int, int* n) { *n = 0; return nullptr; }
const uint32_t* dissidia_xmod_mid_entries(int, int* n) { *n = 0; return nullptr; }
