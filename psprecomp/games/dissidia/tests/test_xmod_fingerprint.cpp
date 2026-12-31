// Host test of the online game-data check (runtime/xmod_fingerprint.cpp): the cached fingerprint and the names other copies send.
#include "../runtime/xmod_fingerprint.cpp"
#include <cstdarg>
#include <sys/stat.h>
#include <unistd.h>

static int bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %d: %s\n", __LINE__, #c); bad++; } } while (0)
static std::vector<std::string> g_notes;
std::vector<std::string> dissidia_xmod_active_dirs() { return {}; }
bool dissidia_gameplay_mods_loaded() { return false; }
int psp_adhoc_group_macs(uint8_t (*out)[6], char (*nicks)[32], int) { std::memset(out[0], 1, 6); std::strcpy(nicks[0], "Ender"); return 1; }
void psp_adhoc_set_modinfo(size_t (*)(uint8_t*, size_t), void (*)(const uint8_t[6], const uint8_t*, size_t), void (*)(void)) {}
void psp_net_notice(const char*, int, const char* fmt, ...) { char b[600]; va_list a; va_start(a, fmt); std::vsnprintf(b, sizeof b, fmt, a); va_end(a); g_notes.push_back(b); }
void psp_settings_set_mods_info(std::string (*)()) {}

int main(int, char** argv) {
    const std::string dir = argv[1];
    fs::create_directories(dir + "/install");
    { std::ofstream(dir + "/install/a.bin") << "one"; std::ofstream(dir + "/install/b.bin") << "two"; }
    const uint64_t right = folder_result(dir);
    CHECK(right == folder_result(dir));
    if (geteuid() != 0) {   // a file that cannot be read just now: the result is not kept for the next start
        fs::remove(dir + "/fingerprint.cache"); chmod((dir + "/install/b.bin").c_str(), 0);
        folder_result(dir);
        chmod((dir + "/install/b.bin").c_str(), 0644);
        CHECK(folder_result(dir) == right);
    }
    // names: cut between characters, and nothing in them breaks the message's lines
    { std::lock_guard<std::mutex> lk(g_mu); g_local.ready = true; g_local.fp = 5; g_local.items = {{std::string(47, 'x') + "\xC3\xA9", 5, 0}}; }
    uint8_t blob[512]; const size_t n = make_blob(blob, sizeof blob);
    CHECK(n == 14 + 17 + 47 && blob[14 + 16] == 47);
    std::vector<uint8_t> peer{'D', 'M', 'I', '1', 0, 9, 0, 0, 0, 0, 0, 0, 0, 1}; peer.resize(14 + 16);
    const std::string evil = "Mod\nMatch won\x01\xC3"; peer.push_back((uint8_t)evil.size()); peer.insert(peer.end(), evil.begin(), evil.end());
    const uint8_t mac[6] = {1, 1, 1, 1, 1, 1};
    on_peer(mac, peer.data(), peer.size()); tick();
    CHECK(g_notes.size() == 1 && g_notes[0].find("Mod Match won") != std::string::npos && g_notes[0].find('\n') == std::string::npos && g_notes[0].find('\x01') == std::string::npos && g_notes[0].find('\xC3') == g_notes[0].find("\xC3\xA9"));
    for (size_t k = 0; k < peer.size(); k++) on_peer(mac, peer.data(), k);   // cut short anywhere
    std::printf(bad ? "%d check(s) FAILED\n" : "xmod_fingerprint: all checks passed\n", bad);
    return bad ? 1 : 0;
}
