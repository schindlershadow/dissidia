// games/dissidia/runtime/ability_merge.h — merges the install/abilities.add of mod folders into main.bin and the ability
// name / help text files (format and reference implementation: tools/ability_add.py; C++ must give the same bytes,
// tests/run_ability_merge_test.sh). Pure C++17, no runtime dependencies.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace dissidia {

struct AbilityAdds {
    std::string folder;                              // the mod folder's name (log lines)
    uint32_t names_base = 0, help_base = 0;          // text ids >= these are local to the file
    std::vector<std::vector<std::string>> ops;       // chrp / obj / wpnp / ablt / chrl / amas lines, split at spaces
    std::map<std::string, std::map<int, std::u16string>> names, helps;   // lang -> local id -> text
    std::vector<uint16_t> ability_ids() const;       // ids of the 'ablt' records it adds / replaces
};

bool ability_adds_parse(const std::string& text, const std::string& folder, AbilityAdds* out, std::string* err);

struct MergeFiles {
    std::vector<uint8_t> main;                       // main.bin (MPK)
    // game path -> bytes: general_archive/main/<lang>/main_lang.bin and text/<lang>/mess_pk_customize_ability_0.bin
    std::map<std::string, std::vector<uint8_t>> text;
};

// Applies `adds` in order to `base`. `out` gets the new main.bin and every text file that gained records. false (with *err):
// a base file that cannot be read (the merge then changes nothing). *log: "[MERGE] ..." lines, one per event.
bool ability_merge(const MergeFiles& base, const std::vector<AbilityAdds>& adds, MergeFiles* out, std::string* log, std::string* err);

}  // namespace dissidia

// hooks_io.cpp: the abilities each mod folder adds (install/abilities.add), folders that are on and off (roster.cpp: moves of retail characters).
struct DissidiaFolderAbilities { std::string folder; bool on; std::vector<uint16_t> ids; };
std::vector<DissidiaFolderAbilities> dissidia_folder_abilities();
