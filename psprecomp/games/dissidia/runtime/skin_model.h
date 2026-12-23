// games/dissidia/runtime/skin_model.h - checks a costume model (GMO) from outside and gives it the retail travel (docs/formats.md).
//
// A costume model carries every animation of its fighter. The `trans_include` bone holds how far the fighter travels, so a costume with
// other curves there changes a fight. skin_model_travel puts the curves of the disc's own model back.
// Pure C++17 without runtime dependencies (host test: tests/run_skin_model_test.sh).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace dissidia_skins {

/// True when every size, reference, curve and vertex index of the model stays inside it and inside the game's limits. Else *why says what is wrong.
bool skin_model_check(const std::vector<uint8_t>& gmo, std::string* why);
/// Gives every motion the retail model has the retail length, rate and `trans_include` curves. False (gmo unchanged) if a motion or the bone is missing.
bool skin_model_travel(std::vector<uint8_t>* gmo, const std::vector<uint8_t>& retail, std::string* why);
/// True when every retail motion is there with the same length, rate and `trans_include` curves, to the byte.
bool skin_model_same_travel(const std::vector<uint8_t>& gmo, const std::vector<uint8_t>& retail);

}  // namespace dissidia_skins
