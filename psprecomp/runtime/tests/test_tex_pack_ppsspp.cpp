// PPSSPP-compatible texture pack: hash functions and key/lookup against a throw-away pack folder.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <sys/stat.h>

#include "psp_tex_pack.h"

std::string psp_io_ms0_host_path() { return "/nonexistent/ms0"; }   // the real one lives in the IO layer

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static std::vector<uint8_t> tiny_png() {   // 1x1 RGBA PNG (red)
    static const uint8_t png[] = {0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A,0,0,0,0x0D,0x49,0x48,0x44,0x52,0,0,0,1,0,0,0,1,8,6,0,0,0,0x1F,0x15,0xC4,0x89,
        0,0,0,0x0D,0x49,0x44,0x41,0x54,0x78,0x9C,0x63,0xF8,0xCF,0xC0,0xF0,0x1F,0,0x05,0x00,0x01,0xFF,0x56,0xC7,0x2F,0x0D,0,0,0,0,0x49,0x45,0x4E,0x44,0xAE,0x42,0x60,0x82};
    return std::vector<uint8_t>(png, png + sizeof png);
}

int main() {
    // published XXH32 / XXH64 test vectors (seed 0)
    CHECK(psp_texpack_xxh32((const uint8_t*)"", 0, 0) == 0x02CC5D05u);
    CHECK(psp_texpack_xxh32((const uint8_t*)"abc", 3, 0) == 0x32D153FFu);
    const char* s = "Nobody inspects the spammish repetition";   // 39 bytes: covers the 16-byte main loop + tails
    CHECK(psp_texpack_xxh32((const uint8_t*)s, std::strlen(s), 0) == 0xE2293B2Fu);

    // contiguous (bufw <= width): the hash is over bpp*bufw*h/8 bytes
    std::vector<uint8_t> mem(4096);
    for (size_t i = 0; i < mem.size(); i++) mem[i] = (uint8_t)(i * 7 + 3);
    uint32_t a = psp_texpack_ppsspp_content_hash(mem.data(), mem.size(), 3 /*8888*/, 16, 8, 16, 2);
    uint32_t b = psp_texpack_ppsspp_content_hash(mem.data(), mem.size(), 3, 16, 8, 16, 2);
    CHECK(a == b && a != 0);
    mem[100] ^= 1;   // inside the 16*8*4 = 512 hashed bytes
    CHECK(psp_texpack_ppsspp_content_hash(mem.data(), mem.size(), 3, 16, 8, 16, 2) != a);
    mem[100] ^= 1;
    mem[600] ^= 1;   // beyond them
    CHECK(psp_texpack_ppsspp_content_hash(mem.data(), mem.size(), 3, 16, 8, 16, 2) == a);
    // with gaps (bufw > width) every row is hashed separately and combined (r*11) ^ row
    uint32_t g = psp_texpack_ppsspp_content_hash(mem.data(), mem.size(), 3, 16, 4, 32, 2);
    CHECK(g != 0);
    mem[16 * 4] ^= 1;   // inside the gap of row 0 (bytes 64..127): not hashed
    CHECK(psp_texpack_ppsspp_content_hash(mem.data(), mem.size(), 3, 16, 4, 32, 2) == g);
    mem[16 * 4] ^= 1;

    // a pack folder with textures.ini: key computation + lookup
    std::string dir = "/tmp/psp_texpack_ppsspp_test";
    std::system(("rm -rf " + dir + " && mkdir -p " + dir + "/ui").c_str());
    setenv("PSPRECOMP_TEXPACK", dir.c_str(), 1);
    setenv("PSPRECOMP_TEXPACK_LOG", "1", 1);
    PspPpssppTex t{};
    t.addr = 0x09123400; t.size_reg = 0x0404; t.fmt = 3; t.width = 16; t.height = 16; t.bufw = 16;
    t.mem = mem.data(); t.mem_len = mem.size();
    const uint32_t ch = psp_texpack_ppsspp_content_hash(mem.data(), mem.size(), 3, 16, 16, 16, 2);
    char key_noaddr[64], key_addr[64];
    std::snprintf(key_noaddr, sizeof key_noaddr, "%016llx%08x", (unsigned long long)0x0404, ch);
    std::snprintf(key_addr, sizeof key_addr, "%016llx%08x", (unsigned long long)(((uint64_t)(0x09123400 & 0x3FFFFFFF) << 32) | 0x0404), ch);
    char key_async[64];
    std::snprintf(key_async, sizeof key_async, "%016llx%08x", (unsigned long long)0x0606, ch);
    {
        std::ofstream ini(dir + "/textures.ini");
        // (saved by Windows Notepad: a UTF-8 byte order mark before the first section)
        ini << "\xEF\xBB\xBF[hashes]\n" << key_noaddr << " = ui/red.png\n"
            << key_async << " = ui/blue.png\n" << "00000000deadbeef00000000 = ui/other.png\n"
            << "\n[options]\nversion = 1\nhash = xxh64\nignoreAddress = true\n";
    }
    { auto p = tiny_png(); std::ofstream f(dir + "/ui/red.png", std::ios::binary); f.write((const char*)p.data(), (std::streamsize)p.size()); }
    { auto p = tiny_png(); std::ofstream f(dir + "/ui/blue.png", std::ios::binary); f.write((const char*)p.data(), (std::streamsize)p.size()); }
    // id packs: a .png wins over an .astc of the same id in its folder, whichever the folder lists first; an .astc alone is an .astc
    const std::string xdir = dir + "/extra";
    std::system(("mkdir -p " + xdir).c_str());
    for (const std::string& pd : {dir, xdir})
        for (int i = 0; i < 8; i++) {
            char id[32]; std::snprintf(id, sizeof id, "/%016x", (pd == dir ? 0x100 : 0x200) + i);
            auto p = tiny_png();
            if (i % 2) { std::ofstream f(pd + id + ".astc", std::ios::binary); f << "no"; }
            if (i != 7) { std::ofstream f(pd + id + ".png", std::ios::binary); f.write((const char*)p.data(), (std::streamsize)p.size()); }
            if (!(i % 2) && i) { std::ofstream f(pd + id + ".astc", std::ios::binary); f << "no"; }
        }
    static std::vector<std::string> extras; extras = {xdir};
    psp_texpack_set_extra_dirs_provider([] { return extras; });
    // a mod folder wins over the pack on the same id: its (unreadable) picture is the one tried
    const std::string mdir = dir + "/mod";
    std::system(("mkdir -p " + mdir).c_str());
    { std::ofstream f(mdir + "/0000000000000102.png", std::ios::binary); f << "no"; }
    static std::vector<std::string> mods; mods = {mdir};
    psp_texpack_set_mod_dirs_provider([] { return mods; });
    for (int i = 0; i < 16; i++) {
        std::vector<uint8_t> p; int pw = 0, ph = 0;
        CHECK(psp_texpack_load_replacement(uint64_t((i < 8 ? 0x100 : 0x200) + i % 8), p, pw, ph) == (i % 8 != 7 && i != 2));
    }
    {   // <id>.shape.png: only beside the mod folder's own picture, and no picture of its own
        for (const std::string& f : {mdir + "/0000000000000102.shape.png", mdir + "/0000000000000300.shape.png", dir + "/0000000000000104.shape.png"}) { auto p = tiny_png(); std::ofstream(f, std::ios::binary).write((const char*)p.data(), (std::streamsize)p.size()); }
        std::vector<uint8_t> p; int pw = 0, ph = 0;
        CHECK(psp_texpack_shape_path(0x102) == mdir + "/0000000000000102.shape.png" && psp_texpack_read_file(psp_texpack_shape_path(0x102), p, pw, ph) && pw == 1 && p.size() == 4);
        CHECK(psp_texpack_shape_path(0x104).empty() && psp_texpack_shape_path(0x201).empty() && !psp_texpack_has(0x300) && !psp_texpack_read_file(mdir + "/none.png", p, pw, ph));
    }
    {   // a stand-in: another picture's file for an id, and only what changed is named for the texture cache
        const auto loads = [](uint64_t id) { std::vector<uint8_t> p; int pw = 0, ph = 0; return psp_texpack_load_replacement(id, p, pw, ph); };
        const auto changed = [] { std::vector<uint64_t> v; psp_texpack_take_changed_ids(v); std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end()); return v; };
        changed();
        psp_texpack_set_stand_ins({{0x102, 0x101}, {0x103, 0x999}});       // 0x102's own is unreadable; 0x999 has no file: 0x103 keeps its own
        CHECK(loads(0x102) && loads(0x103) && changed() == (std::vector<uint64_t>{0x102, 0x103}));
        psp_texpack_set_stand_ins({{0x102, 0x101}});
        CHECK(changed() == std::vector<uint64_t>{0x103});
        psp_texpack_set_stand_ins({});
        CHECK(!loads(0x102) && loads(0x103) && changed() == std::vector<uint64_t>{0x102});
    }
    CHECK(psp_texpack_ppsspp_active());
    std::vector<uint8_t> px; int w = 0, h = 0;
    CHECK(psp_texpack_ppsspp_lookup(t, px, w, h));          // found through the address-less key (ignoreAddress)
    CHECK(w == 1 && h == 1 && px.size() == 4 && px[0] == 255 && px[1] == 0 && px[2] == 0);
    t.size_reg = 0x0505;                                      // another size: other key: miss
    CHECK(!psp_texpack_ppsspp_lookup(t, px, w, h));
    (void)key_addr;
    // asynchronous decode: the first lookup answers "not yet" and names what it waits for, a worker decodes, the repeat answers with the same pixels
    {
        std::vector<uint8_t> ap; int aw = 0, ah = 0;
        psp_texpack_set_async(true);
        t.size_reg = 0x0606;
        psp_texpack_take_pending();
        CHECK(!psp_texpack_ppsspp_lookup(t, ap, aw, ah));
        const uint64_t pend = psp_texpack_take_pending();
        CHECK(pend != 0 && psp_texpack_take_pending() == 0);
        bool ready = false;
        for (int i = 0; i < 2000 && !(ready = psp_texpack_pending_ready(pend)); i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CHECK(ready);
        CHECK(psp_texpack_ppsspp_lookup(t, ap, aw, ah) && aw == 1 && ah == 1 && ap.size() == 4 && ap[0] == 255 && ap[1] == 0 && ap[2] == 0);
        CHECK(psp_texpack_take_pending() == 0 && psp_texpack_pending_ready(pend));   // cached now: an immediate answer, nothing pending
        psp_texpack_set_async(false);
    }
    // a picture a worker has read, but nobody has taken yet, is not handed over once its file changed
    {
        const uint64_t id = 0x1122334455667788ull; const std::string f = dir + "/1122334455667788.png";
        auto put = [&](const std::vector<uint8_t>& b) { std::ofstream(f, std::ios::binary).write((const char*)b.data(), (std::streamsize)b.size()); };
        auto wait = [&] { for (int i = 0; i < 2000; i++) { if (psp_texpack_pending_ready(id)) return true; std::this_thread::sleep_for(std::chrono::milliseconds(1)); } return false; };
        std::vector<uint8_t> ap; int aw = 0, ah = 0;
        put(tiny_png());
        psp_texpack_files_changed(dir, {id});
        psp_texpack_set_async(true);
        CHECK(!psp_texpack_load_replacement(id, ap, aw, ah) && psp_texpack_take_pending() == id);
        CHECK(wait());
        put({'n', 'o', 't', ' ', 'a', ' ', 'p', 'n', 'g'});
        psp_texpack_files_changed(dir, {id});
        CHECK(!psp_texpack_load_replacement(id, ap, aw, ah));   // the old red pixel
        CHECK(wait() && !psp_texpack_load_replacement(id, ap, aw, ah));
        psp_texpack_set_async(false);
    }
    // files that change while the game runs: a picture comes from the first folder that has it, whichever folder the change was in
    {
        auto file = [&](const std::string& d, uint64_t id, const char* ext) { char n[40]; std::snprintf(n, sizeof n, "/%016llx%s", (unsigned long long)id, ext); return d + n; };
        auto png = [&](const std::string& f) { auto p = tiny_png(); std::ofstream(f, std::ios::binary).write((const char*)p.data(), (std::streamsize)p.size()); };
        auto loads = [&](uint64_t id) { std::vector<uint8_t> p; int pw = 0, ph = 0; return psp_texpack_load_replacement(id, p, pw, ph); };
        { std::ofstream(file(xdir, 0x100, ".astc"), std::ios::binary) << "no"; }
        psp_texpack_files_changed(xdir, {0x100}); CHECK(loads(0x100));   // a mod's .astc of an id the main pack has as .png
        png(file(xdir, 0x104, ".png"));
        std::remove(file(dir, 0x104, ".png").c_str()); std::remove(file(dir, 0x104, ".astc").c_str());
        psp_texpack_files_changed(dir, {0x104}); CHECK(psp_texpack_has(0x104) && loads(0x104));   // dropped from the main pack: the mod's
        std::remove(file(xdir, 0x200, ".png").c_str()); std::remove(file(xdir, 0x200, ".astc").c_str());
        psp_texpack_files_changed(xdir, {0x200}); CHECK(!psp_texpack_has(0x200) && !loads(0x200));   // gone everywhere
        png(file(dir, 0x200, ".png")); psp_texpack_files_changed(dir, {0x200}); CHECK(loads(0x200));   // and back
        { std::ofstream(file(mdir, 0x106, ".png"), std::ios::binary) << "no"; }
        psp_texpack_files_changed(mdir, {0x106}); CHECK(!loads(0x106));   // a mod's (unreadable) picture wins over the pack's
        psp_texpack_files_changed(dir, {0x106}); CHECK(!loads(0x106));    // ... also when the pack's changed
        std::remove(file(mdir, 0x106, ".png").c_str());
        psp_texpack_files_changed(mdir, {0x106}); CHECK(loads(0x106));    // gone from the mod: the pack's again
    }
    // a folder named like a picture is a bad picture, not the end of the game
    {
        std::system(("mkdir -p " + dir + "/0000000000000300.png").c_str());
        psp_texpack_files_changed(dir, {0x300}); std::vector<uint8_t> p; int pw = 0, ph = 0;
        CHECK(!psp_texpack_load_replacement(0x300, p, pw, ph));
    }
    // hash = quick: the unaligned path is add/xor over 32-bit words; entries keyed 0000000000000000<hash> match any address/size
    {
        std::vector<uint8_t> q(128);
        for (size_t i = 0; i < q.size(); i++) q[i] = (uint8_t)(i * 7 + 3);
        uint32_t chk = 0;
        for (size_t i = 0; i < 8; i++) { uint32_t a, b; std::memcpy(&a, &q[8 * i], 4); std::memcpy(&b, &q[8 * i + 4], 4); chk += a; chk ^= b; }
        CHECK(psp_texpack_quick_hash(q.data(), 64, false) == chk);
        const uint32_t a1 = psp_texpack_quick_hash(q.data(), 64, true);
        q[40] ^= 1;
        CHECK(psp_texpack_quick_hash(q.data(), 64, true) != a1);
        q[40] ^= 1;
    }
    // a mod folder's skip list: those pictures are not used from it (the pack's or the game's show), and it can change while running
    {
        { std::ofstream f(mdir + "/0000000000000abc.png", std::ios::binary); f << "no"; }
        static std::string list; list = dir + "/skip.txt";
        { std::ofstream f(list); f << "# pictures\n0000000000000abc   # a new id\r\n0000000000000102\n"; }
        static bool hide = false;
        psp_texpack_set_mod_skip_provider([](const std::string&) { return hide ? list : std::string(); });
        psp_texpack_rescan();
        CHECK(psp_texpack_has(0xabc) && psp_texpack_has(0x102));
        hide = true; psp_texpack_rescan();
        CHECK(!psp_texpack_has(0xabc));
        CHECK(psp_texpack_has(0x102));     // the extra folder has it too
        psp_texpack_files_changed(mdir, {0xabc}); CHECK(psp_texpack_has(0x102) && !psp_texpack_has(0xabc));   // a changed file is still skipped
        hide = false; psp_texpack_rescan();
        CHECK(psp_texpack_has(0xabc));
        // the mod's picture was read by a worker, then hidden before anyone took it: the pack's is shown
        { std::ofstream f(list); f << "0000000000000101\n"; }
        { auto p = tiny_png(); p[0] = 0; std::ofstream(mdir + "/0000000000000101.png", std::ios::binary).write((const char*)p.data(), (std::streamsize)p.size()); }
        std::vector<uint8_t> ap; int aw = 0, ah = 0;
        auto wait = [&] { for (int i = 0; i < 2000; i++) { if (psp_texpack_pending_ready(0x101)) return true; std::this_thread::sleep_for(std::chrono::milliseconds(1)); } return false; };
        psp_texpack_rescan(); psp_texpack_set_async(true);
        CHECK(!psp_texpack_load_replacement(0x101, ap, aw, ah) && wait());
        hide = true; psp_texpack_rescan();
        CHECK(!psp_texpack_load_replacement(0x101, ap, aw, ah) && psp_texpack_take_pending() == 0x101);
        CHECK(wait() && psp_texpack_load_replacement(0x101, ap, aw, ah));
        psp_texpack_set_async(false);
    }
    std::system(("rm -rf " + dir).c_str());
    std::printf(failures ? "%d FAILED\n" : "all PPSSPP texture pack tests passed\n", failures);
    return failures ? 1 : 0;
}
