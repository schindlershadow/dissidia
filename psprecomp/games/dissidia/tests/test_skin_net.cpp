// Host test of skin_net.cpp: two players on an in-memory line that loses packets, and a player that lies.
#include "../runtime/skin_net.h"
#include "../runtime/skin_model.h"
#include "skin_model_fixture.h"

#include <cstdio>
#include <cstring>
#include <deque>
#include <random>
#include <zlib.h>

using namespace dissidia_skins;
static int g_bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); g_bad++; } } while (0)

static Sha fake_sha(const Bytes& b) { Sha s{}; uint64_t h = 1469598103934665603ull; for (uint8_t c : b) { h ^= c; h *= 1099511628211ull; } std::memcpy(s.data(), &h, 8); std::memcpy(s.data() + 8, &h, 8); return s; }
static const Mac A{2, 0, 0, 0, 0, 1}, Z{2, 0, 0, 0, 0, 2};

struct Line {   // A <-> Z
    SkinNet a, z;
    std::deque<std::pair<bool, Bytes>> q;   // to z?
    std::mt19937 rnd{7};
    double loss = 0;
    int64_t t = 0;
    size_t most = 0;
    std::function<bool(Bytes&)> edit;       // changes / drops what A sends
    Line() {
        const auto r = [](int f, Bytes* m, std::vector<int>* bones) { if (f != 14) return false; *m = model(); *bones = {1}; return true; };
        a.retail = z.retail = r; a.sha256 = z.sha256 = fake_sha;
        a.send = [this](const Mac&, Bytes b) { if (!edit || edit(b)) q.emplace_back(true, std::move(b)); };
        z.send = [this](const Mac&, Bytes b) { q.emplace_back(false, std::move(b)); };
    }
    void run(int ticks) {
        for (int i = 0; i < ticks; i++) {
            t += 30000;
            a.tick({Z}, t); z.tick({A}, t);
            for (size_t n = q.size(); n; n--) {
                auto [to_z, b] = std::move(q.front()); q.pop_front();
                if (std::uniform_real_distribution<>(0, 1)(rnd) < loss) continue;
                (to_z ? z : a).on_message(to_z ? A : Z, b.data(), b.size(), t);
            }
            most = std::max(most, z.held(A));
        }
    }
};
static Bytes noise(size_t n, unsigned seed) { std::mt19937 r(seed); Bytes b(n); for (auto& c : b) c = uint8_t(r()); return b; }
static SkinFiles skin(Opt o = {}) {
    SkinFiles f; f.model = model(o);
    f.aura = words({1, 1}); f.aura.resize(88, 9);
    f.face = gim(64, 64); { const Bytes n = noise(64 * 64 * 4, 3); std::memcpy(&f.face[f.face.size() - n.size()], n.data(), n.size()); }   // (does not pack: many pieces)
    return f;
}

int main() {
    const SkinFiles good = skin();
    std::string why;
    CHECK(skin_net_check(good, model(), {1}, &why)); if (!why.empty()) std::printf("%s\n", why.c_str());

    {   // a whole skin through 10 % loss, byte for byte, and A learns that Z has it
        Line l; l.loss = 0.1;
        CHECK(l.a.pick(0, 14, &good));
        CHECK(l.z.state(A, 0) == SkinState::None);
        l.run(300);
        float p = 0;
        CHECK(l.z.state(A, 0, &p) == SkinState::Ready && p == 1.f && l.z.fighter(A, 0) == 14);
        SkinFiles f; CHECK(l.z.files(A, 0, &f)); CHECK(f.model == good.model && f.aura == good.aura && f.face == good.face);
        CHECK(l.z.state(A, 1) == SkinState::None && l.z.heard(A));
        CHECK(l.a.peer_has(Z, l.z.sha(A, 0)));
        CHECK(l.a.heard(Z) && l.a.state(Z, 0) == SkinState::None);
        l.a.pick(0, 0, nullptr); l.run(100);                       // the pick goes: the memory too
        CHECK(l.z.state(A, 0) == SkinState::None && l.z.held(A) == 0);
        l.a.pick(0, 14, &good); l.run(100); l.t += 3000000; l.z.tick({}, l.t);   // A leaves the group
        CHECK(!l.z.heard(A) && l.z.held(A) == 0);
    }
    {   // both players pick the same skin, in different slots: both ready
        Line l; l.a.pick(0, 14, &good); l.z.pick(1, 14, &good); l.run(120);
        CHECK(l.z.state(A, 0) == SkinState::Ready && l.a.state(Z, 1) == SkinState::Ready && l.z.sha(A, 0) == l.a.sha(Z, 1));
    }
    {   // a second pick in the middle of a transfer: only the new one counts
        SkinFiles other = skin(); other.face = gim(32, 32);
        Line l; l.a.pick(0, 14, &good); l.run(2); CHECK(l.z.state(A, 0) == SkinState::Waiting);
        l.a.pick(0, 14, &other); l.run(100);
        SkinFiles f; CHECK(l.z.files(A, 0, &f) && f.face == other.face);
    }
    const auto fails = [&](const char* what, const SkinFiles& f, std::function<bool(Bytes&)> edit, int fighter = 14) {
        Line l; l.edit = std::move(edit); l.a.pick(0, fighter, &f); l.run(200);
        if (l.z.state(A, 0) != SkinState::Failed) { std::printf("not refused: %s (state %d)\n", what, int(l.z.state(A, 0))); g_bad++; }
        SkinFiles o; CHECK(!l.z.files(A, 0, &o)); CHECK(l.z.held(A) == 0); CHECK(!l.z.why(A, 0).empty()); CHECK(!l.a.peer_has(Z, l.z.sha(A, 0)));
    };
    const auto say = [](std::function<void(Bytes&)> f) { return [f](Bytes& b) { if (b[0] == 'S' && b[2] == 0) f(b); return true; }; };
    const auto w32 = [](Bytes& b, size_t o, uint32_t v) { std::memcpy(&b[o], &v, 4); };
    fails("bytes that do not fit the hash", good, [](Bytes& b) { if (b[0] == 'd') b.back() ^= 1; return true; });
    fails("raw size over the limit", good, say([&](Bytes& b) { w32(b, 36, uint32_t(kNetMaxRaw + 1)); }));
    fails("packed size over the limit", good, say([&](Bytes& b) { w32(b, 40, uint32_t(kNetMaxPacked + 1)); }));
    fails("no size", good, say([&](Bytes& b) { w32(b, 40, 0); }));
    fails("unpacks to more than it said", good, say([&](Bytes& b) { w32(b, 36, 1000); }));
    fails("unpacks to less than it said", good, say([&](Bytes& b) { uint32_t v; std::memcpy(&v, &b[36], 4); w32(b, 36, v + 1); }));
    fails("a fighter the disc does not have", good, nullptr, 77);
    { Opt o; o.index = 200; fails("a broken model", skin(o), nullptr); }
    { Opt o; o.travel = 9; fails("other travel", skin(o), nullptr); }
    { Opt o; o.other = 9; fails("other hits", skin(o), nullptr); }
    { SkinFiles f = good; f.aura.resize(50); fails("a cut aura", f, nullptr); }
    { SkinFiles f = good; f.face.resize(70); fails("a broken picture", f, nullptr); }
    { SkinFiles f = good; f.face.clear(); f.aura.clear(); Line l; l.a.pick(0, 14, &f); l.run(100); CHECK(l.z.state(A, 0) == SkinState::Ready); }   // both are optional

    {   // too big: not sent; endless pieces: memory stays under 4 MB
        SkinFiles f = good; f.face = noise(kNetMaxPacked + 1000, 1);
        Line l; CHECK(!l.a.pick(0, 14, &f)); l.run(30); CHECK(l.z.state(A, 0) == SkinState::None);
        f.face = noise(kNetMaxPacked - 60000, 1);
        Line m; CHECK(m.a.pick(0, 14, &f)); CHECK(m.a.pick(1, 14, &f)); m.run(400);
        CHECK(m.most > kNetMaxPacked && m.most <= 4u << 20);
        for (int i = 0; i < 1000; i++) { Bytes b{'d'}; b.resize(37 + 1024); b[33] = uint8_t(i); m.z.on_message(A, b.data(), b.size(), m.t); }
        CHECK(m.z.held(A) <= 4u << 20);
    }
    {   // noise and cut messages
        Line l; l.a.pick(0, 14, &good); std::mt19937 r(5); std::vector<Bytes> seen;
        l.edit = [&](Bytes& b) { seen.push_back(b); return true; }; l.run(40); l.edit = nullptr;
        for (int i = 0; i < 40000; i++) { Bytes b = seen[r() % seen.size()]; for (int k = r() % 4; k >= 0; k--) b[r() % b.size()] = uint8_t(r()); if (r() % 2) b.resize(r() % (b.size() + 1)); if (b.empty()) continue; Bytes c(b); l.z.on_message(A, c.data(), c.size(), l.t); if (i % 50 == 0) l.run(1); }
        CHECK(l.z.held(A) <= 4u << 20);
    }
    std::printf(g_bad ? "skin_net: %d FAILED\n" : "skin_net: ok\n", g_bad);
    return g_bad != 0;
}
