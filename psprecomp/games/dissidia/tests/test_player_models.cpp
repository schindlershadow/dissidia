// Host test for player_models.cpp: the names of a side's models, which NT's poses, cloth and sounds go by. tests/run_player_models_test.sh
#include "../runtime/player_models.cpp"
#include <vector>
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

std::string dissidia_tagteam_side_model(uint32_t) { return ""; }
int dissidia_tagteam_loading_mine() { return -1; }
int dissidia_tagteam_my_models(bool*, std::set<std::string>&) { return 0; }
int dissidia_comm_local_side() { return 0; }
bool psp_adhoc_in_session() { return false; }
void psp_settings_add_mod_option(const PspModOption&) {}
bool psp_mod_option_on(const PspModOption&) { return false; }
uint32_t psp_kmem_bump_alloc_named(uint32_t, const char*) { return 0; }

int main() {
    std::vector<uint8_t> mem(0x08000000u);
    uint8_t* m = mem.data();
    const auto w32 = [&](uint32_t a, uint32_t v) { std::memcpy(m + psp_off(a), &v, 4); };
    const uint32_t manager = 0x08B00000u, block = 0x09AFB8A0u;
    w32(0x089D4968u, manager);
    for (const uint32_t table : {0x09AFEE58u, 0x0B7C1C00u}) {      // the game's own buffer; where roster.cpp moves a table of more than 1194 rows
        w32(manager, table); w32(table + 4u, 2u);
        const char* names[2] = {"P_NCT200_1P", "P_RIN200_3P"};
        for (uint32_t i = 0; i < 2; i++) { w32(table + 8u + 0x44u * i, 1458u + i); std::strcpy(reinterpret_cast<char*>(m + psp_off(table + 8u + 0x44u * i + 36u)), names[i]); }
        for (uint32_t side = 0; side < 2; side++) { const uint16_t id = static_cast<uint16_t>(1459u - side), none = 0xFFFF; std::memcpy(m + psp_off(block + 0x1060u * side + 0xF3Au), &id, 2); std::memcpy(m + psp_off(block + 0x1060u * side + 0xF3Eu), &none, 2); }
        CHECK(dissidia_side_models(m, 0, true) == std::set<std::string>{"P_RIN200_3P"});
        CHECK(dissidia_side_models(m, 1, false) == std::set<std::string>{"P_NCT200_1P"});
    }
    w32(manager, 0x40000000u); CHECK(dissidia_side_models(m, 0, true).empty());      // no address of the game's
    std::printf("player_models: ok\n");
}
