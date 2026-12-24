// games/dissidia/runtime/skin_net.cpp - see skin_net.h.
//
// Wire (little endian; older builds ignore these types):
//   'S' 1 u8 slot u8 fighter sha256[32] u32 raw u32 packed   my pick for that slot, once a second (fighter 0, zeros: no skin)
//   's' sha256[32] u32 offset u16 length                     request a piece of the packed skin (at most kPiece bytes)
//   'd' sha256[32] u32 offset bytes                          a piece
//   'K' sha256[32]                                           I hold this skin and checked it, once a second
// The hash is of the unpacked form (skin_net_pack).
#include "skin_net.h"
#include "gim_decode.h"
#include "skin_model.h"

#include <zlib.h>

#include <algorithm>
#include <cstring>

namespace dissidia_skins {
namespace {
constexpr size_t kPiece = 1024, kWindow = 24, kMaxAura = 4096, kMaxFace = 128 * 1024, kMaxPeers = 16, kMaxHas = 16;
constexpr int64_t kResendUs = 400000, kSayUs = 1000000, kGoneUs = 2500000;   // (the group list can blink while a room is joined)
const Mac kAll{0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
const Sha kNoSha{};
void put32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back(uint8_t(v >> (8 * i))); }
uint32_t get32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
Bytes head(char type, const Sha& s) { Bytes b{uint8_t(type)}; b.insert(b.end(), s.begin(), s.end()); return b; }
}  // namespace

Bytes skin_net_pack(const SkinFiles& f) {
    Bytes b;
    for (const Bytes* p : {&f.model, &f.aura, &f.face}) put32(b, uint32_t(p->size()));
    for (const Bytes* p : {&f.model, &f.aura, &f.face}) b.insert(b.end(), p->begin(), p->end());
    return b;
}

bool skin_net_unpack(const Bytes& raw, SkinFiles* out) {
    if (raw.size() < 12) return false;
    uint64_t at = 12;
    for (int i = 0; i < 3; i++) at += get32(&raw[size_t(i) * 4]);
    if (at != raw.size()) return false;
    auto p = raw.begin() + 12;
    int i = 0;
    for (Bytes* o : {&out->model, &out->aura, &out->face}) { const auto n = std::ptrdiff_t(get32(&raw[size_t(i++) * 4])); o->assign(p, p + n); p += n; }
    return true;
}

bool skin_net_check(const SkinFiles& f, const Bytes& retail, const std::vector<int>& hit_bones, std::string* why) {
    if (!skin_model_check(f.model, why)) return false;
    if (!skin_model_same_travel(f.model, retail)) { *why = "it moves in another way than the disc's model"; return false; }
    if (!skin_model_same_hits(f.model, retail, hit_bones)) { *why = "it has other hit bones than the disc's model"; return false; }
    if (!f.aura.empty() && (f.aura.size() > kMaxAura || f.aura.size() < 8 || f.aura.size() != 8 + uint64_t(get32(&f.aura[4])) * 80)) { *why = "a damaged aura file"; return false; }
    dissidia::GimImage g;
    if (!f.face.empty() && (f.face.size() > kMaxFace || !dissidia::gim_decode(f.face.data(), f.face.size(), 0, &g) || g.w > 256 || g.h > 256)) { *why = "a damaged picture"; return false; }
    return true;
}

bool SkinNet::pick(int slot, int fighter, const SkinFiles* files) {
    if (slot < 0 || slot >= kNetSlots) return false;
    Own o;
    if (fighter > 0 && files) {
        const Bytes raw = skin_net_pack(*files);
        uLongf n = compressBound(uLong(raw.size()));
        o.packed.resize(n);
        if (raw.size() <= kNetMaxRaw && compress2(o.packed.data(), &n, raw.data(), uLong(raw.size()), 6) == Z_OK && n <= kNetMaxPacked) {
            o.packed.resize(n); o.packed.shrink_to_fit();
            o.fighter = fighter; o.raw = uint32_t(raw.size()); o.sha = sha256(raw);
        } else {
            o = Own();
        }
    }
    const bool ok = o.fighter == fighter;
    own_[size_t(slot)] = std::move(o);
    next_say_ = 0;
    return ok;
}

void SkinNet::on_message(const Mac& from, const uint8_t* d, size_t n, int64_t now) {
    if (n < 33) return;
    Sha s;
    if (d[0] == 'S') {
        if (n != 44 || d[1] != 1 || d[2] >= kNetSlots) return;
        if (!peers_.count(from) && peers_.size() >= kMaxPeers) return;
        Peer& p = peers_[from];
        p.seen = now;
        Got& g = p.slot[d[2]];
        std::memcpy(s.data(), d + 4, 32);
        const uint32_t raw = get32(d + 36), packed = get32(d + 40);
        if (g.fighter == d[3] && g.sha == s && g.raw == raw && g.packed == packed) return;
        g = Got();
        g.fighter = d[3]; g.sha = s; g.raw = raw; g.packed = packed;
        if (!g.fighter) { g = Got(); return; }
        g.state = SkinState::Waiting;
        if (raw < 12 || raw > kNetMaxRaw || !packed || packed > kNetMaxPacked) { g.state = SkinState::Failed; g.why = "it is too big"; return; }
        for (const Own& o : own_)   // the same skin as an own pick: nothing to fetch
            if (o.fighter == g.fighter && o.sha == s && o.raw == raw && o.packed.size() == packed) { g.data = o.packed; g.state = SkinState::Ready; next_say_ = 0; return; }
        return;
    }
    std::memcpy(s.data(), d + 1, 32);
    if (d[0] == 's' && n == 39) {
        const uint32_t off = get32(d + 33);
        for (const Own& o : own_) {
            if (!o.fighter || o.sha != s) continue;
            if (off >= o.packed.size()) return;
            const size_t len = std::min<size_t>({size_t(d[37] | d[38] << 8), kPiece, o.packed.size() - off});
            Bytes b = head('d', s);
            put32(b, off);
            b.insert(b.end(), o.packed.begin() + off, o.packed.begin() + off + std::ptrdiff_t(len));
            send(from, std::move(b));
            return;
        }
        return;
    }
    const auto it = peers_.find(from);
    if (it == peers_.end()) return;
    if (d[0] == 'K' && n == 33) {
        auto& h = it->second.has;
        if (std::find(h.begin(), h.end(), s) != h.end()) return;
        if (h.size() >= kMaxHas) h.erase(h.begin());
        h.push_back(s);
        return;
    }
    if (d[0] != 'd' || n < 38) return;
    const uint32_t off = get32(d + 33);
    const size_t len = n - 37;
    for (Got& g : it->second.slot) {
        if (g.state != SkinState::Waiting || g.sha != s) continue;
        if (off % kPiece || uint64_t(off) + len > g.packed || (len != kPiece && off + len != g.packed)) continue;   // not the shape a sender makes
        if (g.data.empty()) { g.data.assign(g.packed, 0); g.have.assign((g.packed + kPiece - 1) / kPiece, 0); }
        const uint32_t piece = off / kPiece;
        g.asked.erase(piece);
        if (g.have[piece]) continue;
        std::memcpy(&g.data[off], d + 37, len);
        g.have[piece] = 1;
        if (++g.pieces == g.have.size()) finish(g);
    }
}

void SkinNet::finish(Got& g) {
    Bytes raw(g.raw), disc;
    uLongf n = g.raw;
    SkinFiles f;
    std::vector<int> bones;
    if (uncompress(raw.data(), &n, g.data.data(), uLong(g.data.size())) != Z_OK || n != g.raw || sha256(raw) != g.sha || !skin_net_unpack(raw, &f)) g.why = "its bytes are not what was announced";
    else if (!retail(g.fighter, &disc, &bones)) g.why = "the disc has no such fighter";
    else if (skin_net_check(f, disc, bones, &g.why)) g.why.clear();
    else if (g.why.empty()) g.why = "it is damaged";
    g.state = g.why.empty() ? SkinState::Ready : SkinState::Failed;
    if (g.state == SkinState::Failed) Bytes().swap(g.data);
    std::vector<uint8_t>().swap(g.have);
    g.asked.clear();
    next_say_ = 0;
}

void SkinNet::tick(const std::vector<Mac>& group, int64_t now) {
    for (auto it = peers_.begin(); it != peers_.end();) {
        if (std::find(group.begin(), group.end(), it->first) != group.end()) it->second.seen = now;
        if (now - it->second.seen > kGoneUs) it = peers_.erase(it); else ++it;
    }
    if (group.empty()) return;
    if (now >= next_say_) {
        next_say_ = now + kSayUs;
        for (int i = 0; i < kNetSlots; i++) {
            const Own& o = own_[size_t(i)];
            Bytes b{'S', 1, uint8_t(i), uint8_t(o.fighter)};
            b.insert(b.end(), o.sha.begin(), o.sha.end());
            put32(b, o.raw); put32(b, uint32_t(o.packed.size()));
            send(kAll, std::move(b));
        }
        std::vector<Sha> said;
        for (const auto& [m, p] : peers_) for (const Got& g : p.slot)
            if (g.state == SkinState::Ready && std::find(said.begin(), said.end(), g.sha) == said.end()) { said.push_back(g.sha); send(kAll, head('K', g.sha)); }
    }
    for (auto& [m, p] : peers_) for (Got& g : p.slot) {
        if (g.state != SkinState::Waiting) continue;
        const uint32_t pieces = uint32_t((g.packed + kPiece - 1) / kPiece);
        const auto ask = [&](uint32_t piece) {
            Bytes b = head('s', g.sha);
            put32(b, piece * uint32_t(kPiece));
            b.push_back(uint8_t(kPiece & 0xff)); b.push_back(uint8_t(kPiece >> 8));
            g.asked[piece] = now;
            send(m, std::move(b));
        };
        for (auto& [piece, when] : g.asked) if (now - when > kResendUs) ask(piece);
        for (uint32_t i = 0; i < pieces && g.asked.size() < kWindow; i++) if ((g.have.empty() || !g.have[i]) && !g.asked.count(i)) ask(i);
    }
}

const SkinNet::Got* SkinNet::got(const Mac& who, int slot) const {
    const auto it = peers_.find(who);
    return it == peers_.end() || slot < 0 || slot >= kNetSlots ? nullptr : &it->second.slot[size_t(slot)];
}
SkinState SkinNet::state(const Mac& who, int slot, float* progress) const {
    const Got* g = got(who, slot);
    if (progress) *progress = !g ? 0.f : g->state == SkinState::Ready ? 1.f : g->have.empty() ? 0.f : float(g->pieces) / float(g->have.size());
    return g ? g->state : SkinState::None;
}
int SkinNet::fighter(const Mac& who, int slot) const { const Got* g = got(who, slot); return g ? g->fighter : 0; }
const Sha& SkinNet::sha(const Mac& who, int slot) const { const Got* g = got(who, slot); return g ? g->sha : kNoSha; }
std::string SkinNet::why(const Mac& who, int slot) const { const Got* g = got(who, slot); return g ? g->why : std::string(); }
bool SkinNet::files(const Mac& who, int slot, SkinFiles* out) const {
    const Got* g = got(who, slot);
    if (!g || g->state != SkinState::Ready) return false;
    Bytes raw(g->raw);
    uLongf n = g->raw;
    return uncompress(raw.data(), &n, g->data.data(), uLong(g->data.size())) == Z_OK && n == g->raw && skin_net_unpack(raw, out);
}
bool SkinNet::peer_has(const Mac& who, const Sha& sha) const {
    const auto it = peers_.find(who);
    return it != peers_.end() && std::find(it->second.has.begin(), it->second.has.end(), sha) != it->second.has.end();
}
size_t SkinNet::held(const Mac& who) const {
    const auto it = peers_.find(who);
    size_t n = 0;
    if (it != peers_.end()) for (const Got& g : it->second.slot) n += g.data.size();
    return n;
}
void SkinNet::clear() { peers_.clear(); own_ = {}; next_say_ = 0; }

}  // namespace dissidia_skins
