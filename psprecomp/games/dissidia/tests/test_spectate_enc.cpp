// Host test of the publisher's datagram payloads (runtime/spectate_enc.h): what the server's limit of 1200 bytes a datagram leaves room for.
#include "../runtime/spectate_enc.h"
#include <cstdio>
#include <memory>
using namespace spectate;

static int bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %d: %s\n", __LINE__, #c); bad++; } } while (0)

static std::vector<PendEv> events(size_t n, uint8_t text) {
    std::vector<PendEv> v; for (size_t i = 0; i < n; i++) { PendEv p{}; p.seq = uint16_t(i + 1); p.e.type = 30; p.e.tick = 70000; p.e.value = 1 << 28; p.e.nx = text; std::memset(p.e.name, 'x', sizeof p.e.name); v.push_back(p); }
    return v;
}
static size_t sent(const std::vector<PendEv>& v) { size_t n = 0; for (const PendEv& p : v) n += p.sent > 0; return n; }

int main() {
    auto t = std::make_unique<TickEntry[]>(4);   // sixteen fighters and 32 objects, all moving
    for (int k = 0; k < 4; k++) {
        t[k].tick = uint32_t(70000 + k); t[k].mask = 0xFFFF; t[k].emask = 0xFFFFFFFFu;
        for (int i = 0; i < MAXF; i++) { FSnap& f = t[k].f[i]; f.x = float(k * 600 - 900); f.y = float(i * k * 20); f.z = float(900 - k * 600); f.script = uint16_t(k); f.hp = uint32_t(60000 - k * 20000); f.brv = int16_t(k * 9000); f.yaw = uint8_t(k * 90); f.ex = uint8_t(k); f.flags = uint16_t(k); }
        for (int i = 0; i < MAXENT; i++) { EntSnap& e = t[k].en[i]; e.gen = uint8_t(k); e.kind = EK_BULLET; e.x = float(k * 100); }
    }
    Buf b;
    { std::vector<PendEv> none; const size_t n = pack_ticks(b, t.get(), 4, none, MAXF); CHECK(b.size() <= MAX_PAYLOAD); CHECK(n >= 1 && n < 4); CHECK(b[4] == n && b[8] == 0); }
    {   // the captions of the intro: every event is as long as they get
        auto p = events(32, 32); const size_t n = pack_ticks(b, t.get(), 1, p, 2); CHECK(n == 1); CHECK(b.size() <= MAX_PAYLOAD);
        CHECK(b[8] == sent(p) && sent(p) >= 20 && sent(p) < 32); CHECK(p[0].sent == 1 && p[31].sent == 0);   // the oldest first, the rest waits
    }
    { auto p = events(40, 0); CHECK(pack_ticks(b, t.get(), 1, p, 2) == 1); CHECK(b[8] == 32 && sent(p) == 32 && b.size() <= MAX_PAYLOAD); }
    { auto p = events(3, 32); const size_t n = pack_ticks(b, t.get(), 4, p, MAXF); CHECK(n >= 1 && b.size() <= MAX_PAYLOAD); CHECK(sent(p) >= 1); }   // events get through whatever the ticks need
    {   // every object of every tick, in as many datagrams as it takes
        size_t at = 0, parts = 0; while (at < 4) { const size_t n = pack_ents(b, &t[at], 4 - at); CHECK(n >= 1); CHECK(b.size() <= MAX_PAYLOAD); CHECK(b[4] == n); uint32_t first; std::memcpy(&first, b.data(), 4); CHECK(first == 70000 + at); at += n; parts++; if (!n) break; }
        CHECK(at == 4 && parts >= 2);
    }
    CHECK(seq_le(5, 5) && seq_le(4, 5) && !seq_le(6, 5) && seq_le(65535, 2));
    std::printf(bad ? "%d check(s) FAILED\n" : "spectate_enc: all checks passed\n", bad);
    return bad ? 1 : 0;
}
