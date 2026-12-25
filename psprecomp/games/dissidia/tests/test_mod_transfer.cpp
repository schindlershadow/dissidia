// Host test for runtime/mod_transfer.cpp: both sides in one process, over this machine's own network. tests/run_mod_transfer_test.sh runs it.
#include "../runtime/mod_transfer.h"

#include <arpa/inet.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace dissidia_transfer;
static int g_fail = 0;
static void check(const char* what, bool ok) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); g_fail += !ok; }
static void put(const fs::path& p, const std::string& s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
static std::string text(const fs::path& p) { std::ifstream f(p, std::ios::binary); return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); }
static std::string draw(const char* n, int v) { return std::string("{\"name\": \"") + n + "\", \"u\": {\"a\": [" + std::to_string(v) + ", \"]}\"]}}"; }

struct Run { std::string sent, got, phone_code, pc_code; };
static Run transfer(const fs::path& pc, const fs::path& phone, bool confirm = true, uint64_t stop_after_copying = 0) {
    Run r;
    Control a, b;
    std::thread t([&] { r.got = get(phone.string(), "Test Phone", b, [&](const std::string& s) {
        const size_t k = s.find("code ");
        if (r.phone_code.empty() && k != std::string::npos) r.phone_code = s.substr(k + 5, 4);
        if (stop_after_copying && s.compare(0, 7, "Copying") == 0) b.stop = true;
    }); });
    r.sent = send(pc.string(), a, [&](const std::string& s) {
        if (s.compare(0, 6, "Found ") != 0) return;
        r.pc_code = s.substr(s.find("code ") + 5, 4);
        if (confirm) a.go = true; else a.stop = true;
    });
    if (!confirm) b.stop = true;
    t.join();
    return r;
}
// A PC that sends `list` as its list; true when the phone refuses it.
static bool hostile(const fs::path& phone, const std::string& list, std::string* said) {
    Control b;
    std::string code;
    std::mutex mu;
    std::thread t([&] { *said = get(phone.string(), "x", b, [&](const std::string& s) { const size_t k = s.find("code "); std::lock_guard<std::mutex> l(mu); if (code.empty() && k != std::string::npos) code = s.substr(k + 5, 4); }); });
    // hear its port the way the PC does
    const int u = socket(AF_INET, SOCK_DGRAM, 0);
    int one = 1;
    setsockopt(u, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET; a.sin_port = htons(1900);
    (void)!bind(u, reinterpret_cast<sockaddr*>(&a), sizeof a);
    ip_mreq m{};
    inet_pton(AF_INET, "239.255.255.250", &m.imr_multiaddr);
    setsockopt(u, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m);
    int port = 0;
    while (!port) {
        char buf[1500];
        const ssize_t n = recv(u, buf, sizeof buf - 1, 0);
        if (n <= 0) continue;
        buf[n] = 0;
        std::lock_guard<std::mutex> l(mu);
        if (const char* p = std::strstr(buf, "X-PORT: "); p && std::strstr(buf, ("X-CODE: " + code).c_str())) port = std::atoi(p + 8);
    }
    close(u);
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    a.sin_port = htons(uint16_t(port)); inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    (void)!connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a);
    const uint32_t len = uint32_t(list.size());
    const std::string msg = "DSMODS1\n" + code + std::string(reinterpret_cast<const char*>(&len), 4) + list;
    (void)!::send(s, msg.data(), msg.size(), 0);
    uint32_t answer = 0;
    (void)!recv(s, &answer, 4, MSG_WAITALL);
    close(s);
    t.join();
    return answer == 0xFFFFFFFFu;
}

int main(int, char** argv) {
    const fs::path pc = fs::path(argv[1]) / "pc", phone = fs::path(argv[1]) / "phone";
    const std::string big(3 * 1024 * 1024 + 5, 'B'), js = "{\"name\": \"x\", \"enabled\": true}";
    put(pc / "bartz-nt/mod.json", js); put(pc / "bartz-nt/install/obj/p_fiv100_1p.gmo", big); put(pc / "bartz-nt/install/obj/empty.lod", "");
    put(pc / "cloud-nt/mod.json", js); put(pc / "cloud-nt/install/textures/a.png", "cloud"); put(pc / "cloud-nt/install/run.sh", "no");
    put(pc / "off-mod/mod.json", "{\"enabled\": false}"); put(pc / "off-mod/install/obj/x.gmo", "x");
    put(pc / "patch/mod.json", "{\"kind\": \"xdelta\"}"); put(pc / "patch/install/a.bin", "x");
    put(pc / "fx_shaders/manifest.json", "{\"version\": 1, \"draws\": [" + draw("lit/bartz-nt/0", 2) + "," + draw("lit/off-mod/0", 2) + "," + draw("glow", 2) + "]}");
    put(pc / "fx_shaders/lit/character.frag", "void main(){}"); put(pc / "fx_shaders/lit/bartz-nt/m.png", "mat"); put(pc / "fx_shaders/lit/off-mod/m.png", "mat");
    put(phone / "bartz-nt/mod.json", "{\"name\": \"x\", \"enabled\": false}"); put(phone / "bartz-nt/install/obj/old.gmo", "old");
    put(phone / "mine/mod.json", js); put(phone / "mine/install/obj/m.gmo", "mine");
    put(phone / "fx_shaders/manifest.json", "{\"version\": 1, \"textures\": {\"t\": [1]}, \"draws\": [" + draw("lit/bartz-nt/0", 1) + "," + draw("lit/mine/0", 1) + "]}");

    Run r = transfer(pc, phone);
    std::printf("pc: %s\nphone: %s\n", r.sent.c_str(), r.got.c_str());
    check("both sides show the same code", r.pc_code.size() == 4 && r.pc_code == r.phone_code);
    check("a changed mod is updated, its old file gone", text(phone / "bartz-nt/install/obj/p_fiv100_1p.gmo") == big && fs::exists(phone / "bartz-nt/install/obj/empty.lod") && !fs::exists(phone / "bartz-nt/install/obj/old.gmo"));
    check("a mod that is off on the phone stays off", text(phone / "bartz-nt/mod.json").find("false") != std::string::npos);
    check("a new mod arrives", text(phone / "cloud-nt/install/textures/a.png") == "cloud" && text(phone / "cloud-nt/mod.json") == js);
    check("programs, mods that are off and ISO patches stay on the PC", !fs::exists(phone / "cloud-nt/install/run.sh") && !fs::exists(phone / "off-mod") && !fs::exists(phone / "patch") && !fs::exists(phone / "fx_shaders/lit/off-mod"));
    check("the phone's own mods are untouched", text(phone / "mine/install/obj/m.gmo") == "mine");
    const std::string m = text(phone / "fx_shaders/manifest.json");
    check("the shader list is merged by fighter", m.find(draw("lit/bartz-nt/0", 2)) != std::string::npos && m.find(draw("lit/bartz-nt/0", 1)) == std::string::npos && m.find(draw("lit/mine/0", 1)) != std::string::npos &&
          m.find("off-mod") == std::string::npos && m.find("glow") == std::string::npos && m.find("\"t\": [1]") != std::string::npos && text(phone / "fx_shaders/lit/bartz-nt/m.png") == "mat");
    check("nothing temporary is left", !fs::exists(phone / ".transfer_tmp"));

    fs::remove(phone / "cloud-nt/install/textures/a.png");
    r = transfer(pc, phone);
    check("a missing file alone is fetched again", text(phone / "cloud-nt/install/textures/a.png") == "cloud" && r.got.compare(0, 11, "Copied 1 MB") == 0);
    put(pc / "bartz-nt/install/obj/p_fiv100_1p.gmo", std::string(big.size(), 'C'));
    r = transfer(pc, phone, true, 1);
    check("stopped half way: the installed mod is still the old one, whole", r.got.compare(0, 7, "Stopped") == 0 && text(phone / "bartz-nt/install/obj/p_fiv100_1p.gmo") == big);
    r = transfer(pc, phone, false);
    check("not confirmed on the PC: nothing is sent", r.sent.compare(0, 7, "Stopped") == 0 && text(phone / "bartz-nt/install/obj/p_fiv100_1p.gmo") == big);

    const std::string h = "5 0000000000000000 ";
    std::string said;
    for (const std::string& l : {"F ../x\n" + h + "install/a\n", "F x\n" + h + "install/../../../evil\n", "F x\n" + h + "/etc/evil\n", "F x\n" + h + "install/a.sh\n", "F x\n" + h + "other/a.bin\n",
                                 std::string("F x\n99999999999 0000000000000000 install/a.bin\n"), "F x\n" + h + "install/a.bin\n" + h + "install/a.bin\n", std::string("F x\nrubbish\n"), "F x\n" + h + "install/a"})
        check(("refused: " + l.substr(0, l.size() - 1)).c_str(), hostile(phone, l, &said) && said.compare(0, 10, "Not copied") == 0 && !fs::exists(phone / "x"));
    check("a full fx path is safe, a parent folder is not", safe_path("lit/bartz-nt/a b.png") && !safe_path("a/..") && !safe_path("a//b") && !safe_path("c:\\x") && !safe_path(""));
    std::printf("%s (test_mod_transfer)\n", g_fail ? "FAILED" : "ok");
    return g_fail != 0;
}
