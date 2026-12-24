// games/dissidia/runtime/skin_net.h - the picked skins of an online group, sent over the ad-hoc side channel (docs/multiplayer.md "Skins").
//
// Every player announces the skins of his picks; the others fetch what they do not have. Nothing a peer says is trusted: sizes are capped
// before anything is allocated, the hash must fit, and the model must pass the same checks as a local one, with the disc's travel and
// hit bones to the byte.
// This class has no dependency on the running game (host test: tests/run_skin_net_test.sh). Not thread safe: the caller locks.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace dissidia_skins {

using Bytes = std::vector<uint8_t>;
using Mac = std::array<uint8_t, 6>;
using Sha = std::array<uint8_t, 32>;

constexpr int kNetSlots = 2;                        // a player's main and tag-in
constexpr size_t kNetMaxRaw = 3u * 1024 * 1024 + 256 * 1024;   // model, aura and picture unpacked
constexpr size_t kNetMaxPacked = 2u * 1024 * 1024;  // ... and as sent (kept in memory: at most 4 MB per player)

struct SkinFiles { Bytes model, aura, face; };
enum class SkinState { None, Waiting, Ready, Failed };

Bytes skin_net_pack(const SkinFiles& f);                               // raw form: 3 x u32 size, then the files
bool skin_net_unpack(const Bytes& raw, SkinFiles* out);                // false: the sizes do not add up
/// Everything a received skin must be. `retail` is the disc's model of that fighter, `hit_bones` the bones its hits read (skin_hit_bones).
bool skin_net_check(const SkinFiles& f, const Bytes& retail, const std::vector<int>& hit_bones, std::string* why);

class SkinNet {
public:
    std::function<void(const Mac&, Bytes)> send;                       // ff:ff:ff:ff:ff:ff = everyone in the group
    std::function<bool(int fighter, Bytes* model, std::vector<int>* hit_bones)> retail;   // the disc's first costume
    std::function<Sha(const Bytes&)> sha256;

    /// This player's pick for a slot. fighter 0 = no skin there. False: the skin is too big to send.
    bool pick(int slot, int fighter, const SkinFiles* files);
    void on_message(const Mac& from, const uint8_t* d, size_t n, int64_t now_us);
    void tick(const std::vector<Mac>& group, int64_t now_us);          // about every 30 ms

    /// None also while nothing was heard from that player. `progress` 0..1.
    SkinState state(const Mac& who, int slot, float* progress = nullptr) const;
    int fighter(const Mac& who, int slot) const;                       // 0 = none
    bool files(const Mac& who, int slot, SkinFiles* out) const;        // of a Ready one
    const Sha& sha(const Mac& who, int slot) const;
    /// `who` said that it holds this skin, checked.
    bool peer_has(const Mac& who, const Sha& sha) const;
    bool heard(const Mac& who) const { return peers_.count(who) != 0; }
    size_t held(const Mac& who) const;                                 // bytes in memory for that player
    std::string why(const Mac& who, int slot) const;                   // of a Failed one
    void clear();                                                      // received skins and own picks

private:
    struct Got {
        int fighter = 0;
        Sha sha{};
        uint32_t raw = 0, packed = 0;
        SkinState state = SkinState::None;
        std::string why;
        Bytes data;                              // packed
        std::vector<uint8_t> have;               // per piece
        size_t pieces = 0;
        std::map<uint32_t, int64_t> asked;       // piece -> when
    };
    struct Peer { std::array<Got, kNetSlots> slot; std::vector<Sha> has; int64_t seen = 0; };
    struct Own { int fighter = 0; Sha sha{}; uint32_t raw = 0; Bytes packed; };
    void finish(Got& g);
    const Got* got(const Mac& who, int slot) const;
    std::map<Mac, Peer> peers_;
    std::array<Own, kNetSlots> own_;
    int64_t next_say_ = 0;
};

}  // namespace dissidia_skins
