// games/dissidia/runtime/model_anims.h — one fighter model file (.gmo) with the animations of another.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace dissidia {

// A fighter's .gmo holds one block of animations and one block with the skeleton, meshes and textures. An NT model keeps retail's
// animations, so where it replaces a file of a moves mod (Bartz's Dissidia (2008) moves) those moves would have none.
// `model` with the animation block of `donor`; empty when the two blocks are the same or `why` says what does not fit (the animations name
// their bones by number: both files need the same list of bones).
std::vector<uint8_t> model_with_anims(const std::vector<uint8_t>& model, const std::vector<uint8_t>& donor, std::string* why);

}  // namespace dissidia
