// mod_transfer.cpp - Settings > Mods > Send Mods to a Phone (PC) / Get Mods from a PC (Android).
//
// The phone announces itself (SSDP multicast and broadcast, UDP 1900) with its name, a 4-digit code and a TCP port; the PC shows both and
// connects once the player confirms. That way round no firewall of the PC is in the way: ufw lets SSDP in, the rest goes out.
// Over TCP: PC "DSMODS1\n" + code, u32 length, list; phone u32 count + u32 numbers of the files it wants; PC those files in that order; phone "DONE".
// The list: "F <folder>" lines, each followed by its files as "<size> <hash> <path>". The last folder can be fx_shaders, the one shared by all
// mods: the fighters' own lit/<folder>/ files, the shaders, and a manifest whose draws are merged into the phone's.
// The phone trusts nothing in the list: names, paths, sizes and hashes are checked, programs refused (as in modzip_import.cpp).
// shortcut: whoever is on the same network can listen in (no encryption), use TLS if it ever leaves the home network.
#include "mod_transfer.h"

#include "modzip_import.h"
#include "psp_env_hot.h"
#include "psp_platform.h"
#include "psp_settings.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <ifaddrs.h>
#include <net/if.h>
#endif
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0   // Windows has no SIGPIPE, macOS a socket option
#endif

namespace fs = std::filesystem;

namespace dissidia_transfer {
namespace {

constexpr char kHello[] = "DSMODS1\n";
constexpr char kGroup[] = "239.255.255.250";
constexpr uint16_t kPort = 1900;
constexpr char kService[] = "urn:psprecomp-mods:1";
constexpr char kFx[] = "fx_shaders";
constexpr size_t kMaxList = 32u << 20, kMaxFiles = 200000, kBlock = 1u << 20;
constexpr uint64_t kMaxFile = 1ull << 30, kMaxTotal = 64ull << 30;
using Clock = std::chrono::steady_clock;

std::string u8(const fs::path& p) { return p.u8string(); }
std::string slashes(const fs::path& p) { std::string s = p.generic_u8string(); return s; }
std::string mb(uint64_t b) { return std::to_string((b + (1 << 20) - 1) >> 20) + " MB"; }

std::string read_text(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
bool write_text(const fs::path& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(s.data(), std::streamsize(s.size()));
    f.close();
    return bool(f);
}

struct Hash {   // over the bytes in pieces of any size that is a multiple of 8, except the last
    uint64_t x = 0x9E3779B97F4A7C15ull;
    void add(const uint8_t* p, size_t n) {
        const auto mix = [this](uint64_t v) { x = (x ^ v) * 0xFF51AFD7ED558CCDull; x ^= x >> 32; };
        for (; n >= 8; p += 8, n -= 8) { uint64_t v; std::memcpy(&v, p, 8); mix(v); }
        if (n) { uint64_t v = 0; std::memcpy(&v, p, n); mix(v ^ (uint64_t(n) << 56)); }
    }
};
bool hash_file(const fs::path& p, uint64_t size, std::vector<uint8_t>& buf, uint64_t* h) {
    std::ifstream f(p, std::ios::binary);
    Hash a;
    buf.resize(kBlock);
    while (size) {
        const size_t n = size_t(std::min<uint64_t>(size, kBlock));
        if (!f.read(reinterpret_cast<char*>(buf.data()), std::streamsize(n))) return false;
        a.add(buf.data(), n);
        size -= n;
    }
    *h = a.x;
    return true;
}

// ---- sockets
struct Sock {
    int fd = -1;
    Sock() = default;
    explicit Sock(int f) : fd(f) {}
    Sock(const Sock&) = delete;
    Sock& operator=(const Sock&) = delete;
    ~Sock() { if (fd >= 0) psp_plat::close_socket(fd); }
};
void no_block(int fd) {
#ifdef _WIN32
    psp_plat::set_nonblocking(fd);
#else
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
#endif
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}
bool wait_for(int fd, short ev, int ms) {
    struct pollfd p{};
    p.fd = decltype(p.fd)(fd);
    p.events = ev;
    return psp_plat::poll_(&p, 1, ms) > 0;
}
// All n bytes, or false: stopped, closed, or nothing moved for `quiet_s` seconds.
bool xfer(int fd, uint8_t* p, size_t n, bool out, const Control& c, int quiet_s) {
    auto last = Clock::now();
    while (n) {
        if (c.stop) return false;
        if (!wait_for(fd, out ? POLLOUT : POLLIN, 200)) {
            if (Clock::now() - last > std::chrono::seconds(quiet_s)) return false;
            continue;
        }
        const int want = int(std::min<size_t>(n, 1u << 18));
        const int r = int(out ? ::send(fd, reinterpret_cast<const char*>(p), want, MSG_NOSIGNAL) : ::recv(fd, reinterpret_cast<char*>(p), want, 0));
        if (r == 0) return false;
        if (r < 0) {
#ifdef _WIN32
            if (WSAGetLastError() == WSAEWOULDBLOCK) continue;
#else
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) continue;
#endif
            return false;
        }
        p += r; n -= size_t(r); last = Clock::now();
    }
    return true;
}
bool put(int fd, const void* p, size_t n, const Control& c, int quiet_s = 30) { return xfer(fd, const_cast<uint8_t*>(static_cast<const uint8_t*>(p)), n, true, c, quiet_s); }
bool take(int fd, void* p, size_t n, const Control& c, int quiet_s = 30) { return xfer(fd, static_cast<uint8_t*>(p), n, false, c, quiet_s); }
// numbers travel little-endian, as every machine the game runs on stores them

std::vector<in_addr> local_addrs() {   // this machine's own IPv4 addresses
    std::vector<in_addr> v;
#ifdef _WIN32
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    INTERFACE_INFO info[32]; DWORD got = 0;
    if (s != INVALID_SOCKET && WSAIoctl(s, SIO_GET_INTERFACE_LIST, nullptr, 0, info, sizeof info, &got, nullptr, nullptr) == 0)
        for (DWORD i = 0; i < got / sizeof(INTERFACE_INFO); i++) if (info[i].iiFlags & IFF_UP) v.push_back(info[i].iiAddress.AddressIn.sin_addr);
    if (s != INVALID_SOCKET) closesocket(s);
#else
    ifaddrs* ifs = nullptr;
    if (getifaddrs(&ifs) == 0) {
        for (ifaddrs* f = ifs; f; f = f->ifa_next)
            if (f->ifa_addr && f->ifa_addr->sa_family == AF_INET && (f->ifa_flags & IFF_UP)) v.push_back(reinterpret_cast<sockaddr_in*>(f->ifa_addr)->sin_addr);
        freeifaddrs(ifs);
    }
#endif
    return v;
}
bool home_network(uint32_t a) {   // host order: only private addresses, never the internet
    return a >> 24 == 10 || a >> 24 == 127 || a >> 20 == (172u << 4 | 1) || a >> 16 == (192u << 8 | 168) || a >> 16 == (169u << 8 | 254);
}
std::string plain(const std::string& s) {   // a name from the network, fit to show
    std::string o;
    for (char ch : s) if (ch >= 32 && ch < 127) o += ch;
    if (o.size() > 40) o.resize(40);
    return o.empty() ? "device" : o;
}
std::string field(const std::string& msg, const char* key) {
    const size_t k = msg.find(std::string("\r\n") + key + ": ");
    if (k == std::string::npos) return "";
    const size_t b = k + 4 + std::strlen(key), e = msg.find("\r\n", b);
    return e == std::string::npos ? "" : msg.substr(b, e - b);
}
bool digits(const std::string& s, size_t max) { return !s.empty() && s.size() <= max && s.find_first_not_of("0123456789") == std::string::npos; }

// ---- the list
struct File { uint64_t size = 0, hash = 0; std::string path; fs::path from; };
struct Folder { std::string name; std::vector<File> files; };

bool part_ok(const std::string& s) {
    if (s.empty() || s.size() > 200 || s == "." || s == ".." || s.back() == '.' || s.back() == ' ') return false;
    for (unsigned char ch : s) if (ch < 32 || ch == 127 || std::strchr("<>:\"|?*\\/", ch)) return false;
    return true;
}
bool folder_ok(const std::string& s) { return part_ok(s) && s[0] != '.' && s[0] != '_' && s.size() <= 100; }

// the draws of a manifest: where the array starts and ends, and each {...} in it
bool split_draws(const std::string& t, size_t* from, size_t* to, std::vector<std::string>* out) {
    size_t i = t.find("\"draws\"");
    if (i == std::string::npos || (i = t.find('[', i)) == std::string::npos) return false;
    *from = ++i;
    int depth = 0;
    size_t start = 0;
    for (bool str = false; i < t.size(); i++) {
        const char ch = t[i];
        if (str) { if (ch == '\\') i++; else if (ch == '"') str = false; continue; }
        if (ch == '"') str = true;
        else if (ch == '{' || ch == '[') { if (depth++ == 0) start = i; }
        else if (ch == '}' || ch == ']') {
            if (depth == 0) { *to = i; return ch == ']'; }
            if (--depth == 0) out->push_back(t.substr(start, i + 1 - start));
        }
    }
    return false;
}
std::string draw_folder(const std::string& d) {   // "name": "lit/<folder>/0" -> <folder>
    size_t k = d.find("\"name\"");
    if (k == std::string::npos || (k = d.find('"', d.find(':', k))) == std::string::npos || d.compare(k + 1, 4, "lit/") != 0) return "";
    const size_t e = d.find_first_of("/\"", k + 5);
    return e == std::string::npos || d[e] != '/' ? "" : d.substr(k + 5, e - k - 5);
}

std::vector<Folder> list_mods(const fs::path& mods, const Control& c, const Say& say) {
    std::vector<Folder> out;
    std::error_code ec;
    auto tree = [&](Folder& f, const fs::path& root, const std::string& prefix) {
        for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            std::error_code e2;
            if (!it->is_regular_file(e2)) continue;
            File x;
            x.path = prefix + slashes(it->path().lexically_relative(root));
            x.from = it->path();
            x.size = it->file_size(e2);
            if (!e2 && x.size <= kMaxFile && safe_path(x.path)) f.files.push_back(std::move(x));
        }
        ec.clear();
    };
    Folder fx{kFx, {}};
    for (auto it = fs::directory_iterator(mods, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        Folder f{u8(it->path().filename()), {}};
        const fs::path dir = it->path();
        if (!folder_ok(f.name) || f.name == kFx || !fs::is_directory(dir / "install", e2) || !fs::is_regular_file(dir / "mod.json", e2)) continue;
        const std::string js = read_text(dir / "mod.json");
        if (dissidia_modzip::json_is_off(js) || js.find("\"xdelta\"") != std::string::npos) continue;   // an ISO patch has code: each game installs its own
        f.files.push_back({fs::file_size(dir / "mod.json", e2), 0, "mod.json", dir / "mod.json"});
        const std::error_code keep = ec;
        tree(f, dir / "install", "install/");
        if (fs::is_directory(mods / kFx / "lit" / dir.filename(), e2)) tree(fx, mods / kFx / "lit" / dir.filename(), "lit/" + f.name + "/");
        ec = keep;
        out.push_back(std::move(f));
    }
    std::sort(out.begin(), out.end(), [](const Folder& a, const Folder& b) { return a.name < b.name; });
    if (!fx.files.empty()) {
        for (const char* n : {"lit/character.frag", "manifest.json"}) {
            std::error_code e2;
            const uint64_t size = fs::file_size(mods / kFx / n, e2);
            if (!e2) fx.files.push_back({size, 0, n, mods / kFx / n});
        }
        out.push_back(std::move(fx));
    }
    std::vector<uint8_t> buf;
    size_t n = 0;
    for (Folder& f : out) {
        say("Reading " + f.name + " (" + std::to_string(++n) + " of " + std::to_string(out.size()) + ")");
        std::vector<File> ok;
        for (File& x : f.files) {
            if (c.stop) return {};
            if (hash_file(x.from, x.size, buf, &x.hash)) ok.push_back(std::move(x));
        }
        f.files.swap(ok);
    }
    return out;
}

bool parse_list(const std::string& t, std::vector<Folder>* out, std::string* err) {
    size_t files = 0;
    uint64_t total = 0;
    std::set<std::string> names, paths;
    for (size_t at = 0; at < t.size();) {
        const size_t e = t.find('\n', at);
        if (e == std::string::npos) { *err = "the list is cut off"; return false; }
        const std::string l = t.substr(at, e - at);
        at = e + 1;
        if (l.compare(0, 2, "F ") == 0) {
            const std::string n = l.substr(2);
            if (!folder_ok(n) || !names.insert(n).second) { *err = "a folder name is not allowed"; return false; }
            out->push_back({n, {}});
            paths.clear();
            continue;
        }
        const size_t a = l.find(' '), b = a == std::string::npos ? a : l.find(' ', a + 1);
        if (b == std::string::npos || out->empty() || !digits(l.substr(0, a), 12) || b - a - 1 != 16 ||
            l.find_first_not_of("0123456789abcdef", a + 1) != b) { *err = "the list cannot be read"; return false; }
        File f;
        f.size = std::strtoull(l.c_str(), nullptr, 10);
        f.hash = std::strtoull(l.c_str() + a + 1, nullptr, 16);
        f.path = l.substr(b + 1);
        const bool fx = out->back().name == kFx;
        const bool place = f.path == (fx ? "manifest.json" : "mod.json") || f.path.compare(0, fx ? 4 : 8, fx ? "lit/" : "install/") == 0;
        total += f.size;
        if (!place || !safe_path(f.path) || !paths.insert(f.path).second) { *err = "a file name is not allowed"; return false; }
        if (f.size > kMaxFile || total > kMaxTotal || ++files > kMaxFiles) { *err = "it is too large"; return false; }
        out->back().files.push_back(std::move(f));
    }
    return true;
}

bool move_over(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    fs::rename(from, to, ec);
    return !ec;
}

}  // namespace

bool safe_path(const std::string& rel) {
    if (rel.size() > 400 || dissidia_modzip::bad_ext(rel)) return false;
    for (size_t at = 0;;) {
        const size_t e = rel.find('/', at);
        if (!part_ok(rel.substr(at, e == std::string::npos ? e : e - at))) return false;
        if (e == std::string::npos) return true;
        at = e + 1;
    }
}

std::string merge_fx_manifest(const std::string& mine, const std::string& from, const std::string& folders) {
    size_t a = 0, b = 0, x = 0, y = 0;
    std::vector<std::string> old, add, keep;
    if (!split_draws(from, &x, &y, &add)) return "";
    const std::string base = mine.empty() ? "{\n \"version\": 1,\n \"textures\": {},\n \"draws\": []\n}\n" : mine;
    if (!split_draws(base, &a, &b, &old)) return "";
    const std::string all = "\n" + folders;
    auto ours = [&](const std::string& d) { const std::string f = draw_folder(d); return !f.empty() && all.find("\n" + f + "\n") != std::string::npos; };
    for (std::string& d : old) if (!ours(d)) keep.push_back(std::move(d));
    for (std::string& d : add) if (ours(d)) keep.push_back(std::move(d));
    std::string o = base.substr(0, a);
    for (size_t i = 0; i < keep.size(); i++) o += (i ? ",\n  " : "\n  ") + keep[i];
    return o + "\n " + base.substr(b);
}

std::string send(const std::string& mods, Control& c, const Say& say) {
    psp_plat::net_init();
    Sock u(int(socket(AF_INET, SOCK_DGRAM, 0)));
    int one = 1;
    if (u.fd < 0) return "Not sent: no network\nThe network could not be opened.";
    setsockopt(u.fd, SOL_SOCKET, SO_REUSEADDR, PSP_SOCKOPT_CAST(&one), sizeof one);
#if defined(__APPLE__)
    setsockopt(u.fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one);
#endif
    no_block(u.fd);
    sockaddr_in me{};
    me.sin_family = AF_INET;
    me.sin_port = htons(kPort);
    if (::bind(u.fd, reinterpret_cast<sockaddr*>(&me), sizeof me) != 0)
        return "Not sent: network port 1900 is in use\nAnother program on this PC keeps UDP port 1900 for itself. Close it (a media server, for example) and try again.";
    for (const in_addr& a : local_addrs()) {
        ip_mreq m{};
        inet_pton(AF_INET, kGroup, &m.imr_multiaddr);
        m.imr_interface = a;
        setsockopt(u.fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, PSP_SOCKOPT_CAST(&m), sizeof m);   // an interface without multicast: broadcast is left
    }
    say("Looking for the phone...\nOn the phone open Settings > Mods and choose Get Mods from a PC. Both devices have to be on the same network. Choose this row again to stop.");

    // shortcut: with several phones waiting it takes the first one heard, add a list to choose from if anyone needs it
    sockaddr_in peer{};
    std::string name, code;
    c.go = false;
    const auto until = Clock::now() + std::chrono::minutes(5);
    auto heard = Clock::now();
    while (!c.go) {
        if (c.stop) return "Stopped\nNothing was sent.";
        if (name.empty() && Clock::now() > until) return "No phone found\nNo device asked for mods in five minutes. On the phone choose Settings > Mods > Get Mods from a PC, on the same network as this PC.";
        if (!name.empty() && Clock::now() - heard > std::chrono::seconds(8)) return "The phone stopped waiting\nNothing was sent.";
        if (!wait_for(u.fd, POLLIN, 200)) continue;
        char buf[1500];
        sockaddr_in from{};
        socklen_t fl = sizeof from;
        const int n = int(::recvfrom(u.fd, buf, sizeof buf, 0, reinterpret_cast<sockaddr*>(&from), &fl));
        if (n <= 0) continue;
        const std::string msg(buf, size_t(n));
        const std::string port = field(msg, "X-PORT"), k = field(msg, "X-CODE");
        if (msg.compare(0, 6, "NOTIFY") != 0 || field(msg, "NT") != kService || !digits(port, 5) || k.size() != 4 || !digits(k, 4) || !home_network(ntohl(from.sin_addr.s_addr))) continue;
        const int pn = std::atoi(port.c_str());
        if (pn < 1024 || pn > 65535) continue;
        if (!name.empty()) { if (k == code) heard = Clock::now(); continue; }
        peer = from;
        peer.sin_port = htons(uint16_t(pn));
        code = k;
        name = plain(field(msg, "USN"));
        heard = Clock::now();
        c.go = false;
        say("Found " + name + ", code " + code + ": choose again to send\nThe phone shows the same code? Then choose this row again: the mods that are on are copied to " + name + ".");
    }

    const std::vector<Folder> list = list_mods(fs::u8path(mods), c, say);
    if (c.stop) return "Stopped\nNothing was sent.";
    if (list.empty()) return "Nothing to send\nNo installed mod folder is switched on.";
    std::string text;
    std::vector<const File*> files;
    for (const Folder& f : list) {
        text += "F " + f.name + "\n";
        for (const File& x : f.files) {
            char h[48];
            std::snprintf(h, sizeof h, "%llu %016llx ", (unsigned long long)x.size, (unsigned long long)x.hash);
            text += h + x.path + "\n";
            files.push_back(&x);
        }
    }
    const std::string lost = "Not finished: the connection to " + name + " was lost\nWhat arrived whole is kept. Start it again on both devices and it goes on from there.";
    Sock t(int(socket(AF_INET, SOCK_STREAM, 0)));
    if (t.fd < 0) return lost;
    no_block(t.fd);
    (void)::connect(t.fd, reinterpret_cast<sockaddr*>(&peer), sizeof peer);
    int bad = 0;
    socklen_t bl = sizeof bad;
    if (!wait_for(t.fd, POLLOUT, 10000) || getsockopt(t.fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&bad), &bl) != 0 || bad)
        return "Not sent: " + name + " does not answer\nThe phone was found but could not be reached. Some guest networks keep devices apart.";
    const uint32_t len = uint32_t(text.size());
    uint32_t count = 0;
    if (!put(t.fd, kHello, 8, c) || !put(t.fd, code.data(), 4, c) || !put(t.fd, &len, 4, c) || !put(t.fd, text.data(), text.size(), c)) return lost;
    say("Comparing with " + name + "...");
    if (!take(t.fd, &count, 4, c, 600)) return lost;   // the phone reads its own copies first
    if (count > files.size()) return "Not sent: " + name + " refused it\nThe phone says why.";
    std::vector<uint32_t> want(count);
    if (count && !take(t.fd, want.data(), size_t(count) * 4, c)) return lost;
    uint64_t total = 0, done = 0;
    for (uint32_t i : want) { if (i >= files.size()) return lost; total += files[i]->size; }
    std::vector<uint8_t> buf(kBlock);
    auto shown = Clock::now() - std::chrono::seconds(9);
    for (uint32_t i : want) {
        std::ifstream f(files[i]->from, std::ios::binary);
        for (uint64_t left = files[i]->size; left;) {
            const size_t n = size_t(std::min<uint64_t>(left, kBlock));
            if (!f.read(reinterpret_cast<char*>(buf.data()), std::streamsize(n))) return "Not finished: a file changed\n" + files[i]->path + " could not be read to its end. Try again.";
            if (!put(t.fd, buf.data(), n, c)) return c.stop ? "Stopped\nWhat arrived whole is kept on the phone." : lost;
            left -= n; done += n;
            if (Clock::now() - shown > std::chrono::milliseconds(500)) { shown = Clock::now(); say("Sending " + mb(done) + " of " + mb(total) + "\nTo " + name + ". Choose this row again to stop."); }
        }
    }
    char end[4];
    if (!take(t.fd, end, 4, c, 120) || std::memcmp(end, "DONE", 4) != 0) return lost;
    return "Sent to " + name + (count ? ": " + mb(total) : ": nothing had changed") + "\nRestart the game on the phone to use the mods.";
}

std::string get(const std::string& mods_dir, const std::string& name, Control& c, const Say& say) {
    psp_plat::net_init();
    const fs::path mods = fs::u8path(mods_dir);
    Sock l(int(socket(AF_INET, SOCK_STREAM, 0))), u(int(socket(AF_INET, SOCK_DGRAM, 0)));
    sockaddr_in me{};
    me.sin_family = AF_INET;
    socklen_t ml = sizeof me;
    if (l.fd < 0 || u.fd < 0 || ::bind(l.fd, reinterpret_cast<sockaddr*>(&me), sizeof me) != 0 || ::listen(l.fd, 4) != 0 || getsockname(l.fd, reinterpret_cast<sockaddr*>(&me), &ml) != 0)
        return "No network\nConnect this device to the same network as the PC and try again.";
    no_block(l.fd);
    int one = 1;
    setsockopt(u.fd, SOL_SOCKET, SO_BROADCAST, PSP_SOCKOPT_CAST(&one), sizeof one);
    char code[8];
    std::snprintf(code, sizeof code, "%04u", unsigned(std::random_device{}() % 10000));
    const std::string note = std::string("NOTIFY * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nCACHE-CONTROL: max-age=10\r\nNT: ") + kService + "\r\nNTS: ssdp:alive\r\nUSN: " + plain(name) +
                             "\r\nX-PORT: " + std::to_string(ntohs(me.sin_port)) + "\r\nX-CODE: " + code + "\r\n\r\n";
    say(std::string("Waiting for the PC, code ") + code + "\nOn the PC open the game, then Settings > Mods, and choose Send Mods to a Phone. Both devices have to be on the same network. Choose this row again to stop.");

    // Until a PC that knows the code is there. Anything else that connects is dropped after a few seconds.
    std::unique_ptr<Sock> t;
    auto next = Clock::now();
    const auto until = next + std::chrono::minutes(10);
    while (!t) {
        if (c.stop) return "Stopped\nNothing was copied.";
        if (Clock::now() > until) return "No PC answered\nNothing was copied. On the PC choose Settings > Mods > Send Mods to a Phone.";
        if (Clock::now() >= next) {
            next = Clock::now() + std::chrono::seconds(1);
            sockaddr_in to{};
            to.sin_family = AF_INET;
            to.sin_port = htons(kPort);
            for (const in_addr& a : local_addrs()) {   // on each network it is on, not only the default one
                setsockopt(u.fd, IPPROTO_IP, IP_MULTICAST_IF, PSP_SOCKOPT_CAST(&a), sizeof a);
                inet_pton(AF_INET, kGroup, &to.sin_addr);
                (void)!::sendto(u.fd, note.data(), int(note.size()), MSG_NOSIGNAL, reinterpret_cast<sockaddr*>(&to), sizeof to);
            }
            to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
            (void)!::sendto(u.fd, note.data(), int(note.size()), MSG_NOSIGNAL, reinterpret_cast<sockaddr*>(&to), sizeof to);
        }
        if (!wait_for(l.fd, POLLIN, 200)) continue;
        sockaddr_in from{};
        socklen_t fl = sizeof from;
        auto s = std::make_unique<Sock>(int(::accept(l.fd, reinterpret_cast<sockaddr*>(&from), &fl)));
        if (s->fd < 0 || !home_network(ntohl(from.sin_addr.s_addr))) continue;
        no_block(s->fd);
        char hi[12];
        if (take(s->fd, hi, 12, c, 3) && !std::memcmp(hi, kHello, 8) && !std::memcmp(hi + 8, code, 4)) t = std::move(s);
    }

    const std::string lost = "Not finished: the connection to the PC was lost\nThe mods that arrived whole are kept. Start it again on both devices and it goes on from there.";
    const uint32_t no = 0xFFFFFFFFu;
    uint32_t len = 0;
    if (!take(t->fd, &len, 4, c)) return lost;
    if (len > kMaxList) { put(t->fd, &no, 4, c); return "Not copied: the PC's list is too large"; }
    std::string text(len, 0), err;
    if (!take(t->fd, &text[0], len, c)) return lost;
    std::vector<Folder> list;
    if (!parse_list(text, &list, &err)) { put(t->fd, &no, 4, c); return "Not copied: " + err + "\nNothing was changed."; }

    // What differs, folder by folder
    std::error_code ec;
    std::vector<uint8_t> buf(kBlock);
    std::vector<uint32_t> want;
    std::vector<std::vector<size_t>> need(list.size());
    std::vector<char> leave(list.size(), 0);
    std::string skipped, folders;
    uint64_t total = 0;
    uint32_t number = 0;
    for (size_t i = 0; i < list.size(); i++) {
        const Folder& f = list[i];
        say("Comparing " + f.name + " (" + std::to_string(i + 1) + " of " + std::to_string(list.size()) + ")");
        const fs::path dir = mods / fs::u8path(f.name);
        const bool theirs = f.name != kFx && fs::exists(dir, ec) && !fs::is_regular_file(dir / "mod.json", ec);   // not a mod folder: leave it alone
        leave[i] = theirs;
        if (theirs) skipped += (skipped.empty() ? "" : ", ") + f.name;
        else if (f.name != kFx) folders += f.name + "\n";
        for (size_t k = 0; k < f.files.size(); k++, number++) {
            if (c.stop) return "Stopped\nNothing was copied.";
            const File& x = f.files[k];
            const fs::path p = dir / fs::u8path(x.path);
            uint64_t h = 0;
            ec.clear();
            if (theirs || (fs::is_regular_file(p, ec) && fs::file_size(p, ec) == x.size && !ec && hash_file(p, x.size, buf, &h) && h == x.hash)) continue;
            want.push_back(number);
            need[i].push_back(k);
            total += x.size;
        }
    }
    uint64_t room = 0;
    if (psp_plat::free_bytes(mods_dir.c_str(), &room) && room < total + (256u << 20)) {
        put(t->fd, &no, 4, c);
        return "Not copied: not enough space\n" + mb(total) + " are needed, " + mb(room) + " are free.";
    }
    const fs::path stage = mods / ".transfer_tmp";
    struct Cleanup { fs::path p; ~Cleanup() { std::error_code e; fs::remove_all(p, e); } } cleanup{stage};
    fs::remove_all(stage, ec);
    const uint32_t count = uint32_t(want.size());
    if (!put(t->fd, &count, 4, c) || (count && !put(t->fd, want.data(), want.size() * 4, c))) return lost;

    uint64_t done = 0;
    size_t changed = 0;
    auto shown = Clock::now() - std::chrono::seconds(9);
    for (size_t i = 0; i < list.size(); i++) {
        const Folder& f = list[i];
        const fs::path dir = mods / fs::u8path(f.name), tmp = stage / fs::u8path(f.name);
        for (size_t k : need[i]) {
            const File& x = f.files[k];
            const fs::path p = tmp / fs::u8path(x.path);
            fs::create_directories(p.parent_path(), ec);
            std::ofstream o(p, std::ios::binary | std::ios::trunc);
            Hash h;
            for (uint64_t left = x.size; left;) {
                const size_t n = size_t(std::min<uint64_t>(left, kBlock));
                if (!take(t->fd, buf.data(), n, c)) return c.stop ? "Stopped\nThe mods that arrived whole are kept." : lost;
                h.add(buf.data(), n);
                o.write(reinterpret_cast<const char*>(buf.data()), std::streamsize(n));
                left -= n; done += n;
                if (Clock::now() - shown > std::chrono::milliseconds(500)) {
                    shown = Clock::now();
                    say("Copying " + mb(done) + " of " + mb(total) + "\n" + f.name + " (" + std::to_string(i + 1) + " of " + std::to_string(list.size()) + "). Choose this row again to stop.");
                }
            }
            o.close();
            if (!o) return "Not finished: a file could not be written\n" + f.name + "/" + x.path + ". Is the storage full?";
            if (h.x != x.hash) return "Not finished: a file arrived damaged\n" + f.name + "/" + x.path + ". Try again.";
        }
        if (leave[i]) continue;
        if (f.name == kFx) {   // shared with other mods: only the sent fighters' draws are replaced, nothing is deleted
            if (fs::is_regular_file(tmp / "manifest.json", ec)) {
                const std::string m = merge_fx_manifest(read_text(dir / "manifest.json"), read_text(tmp / "manifest.json"), folders);
                if (m.empty() || !write_text(tmp / "manifest.json", m)) return "Not finished: the shader list could not be merged\nThe mods are copied, their lighting may be missing.";
            }
        } else {
            // a mod that is off here stays off
            if (fs::is_regular_file(tmp / "mod.json", ec) && dissidia_modzip::json_is_off(read_text(dir / "mod.json")) && !write_text(tmp / "mod.json", dissidia_modzip::json_set_off(read_text(tmp / "mod.json"))))
                return "Not finished: a file could not be written\n" + f.name + "/mod.json";
            if (!fs::exists(dir, ec)) { if (!need[i].empty() && !move_over(tmp, dir)) return "Not finished: " + f.name + " could not be moved into place"; changed += !need[i].empty(); continue; }
        }
        for (size_t k : need[i]) if (f.files[k].path != "mod.json" && !move_over(tmp / fs::u8path(f.files[k].path), dir / fs::u8path(f.files[k].path))) return "Not finished: a file could not be replaced\n" + f.name + "/" + f.files[k].path;
        if (f.name != kFx) {   // files the PC's version no longer has
            std::set<std::string> keep;
            for (const File& x : f.files) keep.insert(x.path);
            std::vector<fs::path> gone;
            for (auto it = fs::recursive_directory_iterator(dir / "install", ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                std::error_code e2;
                if (it->is_regular_file(e2) && !keep.count(slashes(it->path().lexically_relative(dir)))) gone.push_back(it->path());
            }
            for (const fs::path& p : gone) fs::remove(p, ec);
            if (fs::is_regular_file(tmp / "mod.json", ec) && !move_over(tmp / "mod.json", dir / "mod.json")) return "Not finished: a file could not be replaced\n" + f.name + "/mod.json";
            changed += !need[i].empty() || !gone.empty();
        }
    }
    put(t->fd, "DONE", 4, c);
    std::string r = changed ? "Copied " + mb(total) + ", restart the game\n" + std::to_string(changed) + " of " + std::to_string(list.size()) + " folders were new or changed. They are used from the next start."
                            : "Everything is up to date\nThe PC has nothing newer.";
    if (!skipped.empty()) r += "\nLeft alone, because a folder of that name here is not a mod: " + skipped + ".";
    return r;
}

}  // namespace dissidia_transfer

// ---------------------------------------------------------------------------------------------------- Settings > Mods hook
#ifndef MODTRANSFER_HOST_TEST
std::string dissidia_mods_dir();   // hooks_io.cpp

namespace {

struct {
    std::mutex mu;
    std::atomic<bool> busy{false};
    unsigned revision = 0;
    std::string text;
    void set(const std::string& t) { std::lock_guard<std::mutex> lk(mu); text = t; ++revision; }
} g_prog;
dissidia_transfer::Control g_ctl;
std::atomic<bool> g_found{false};   // the text asks for a second press

std::string device_name() {
#ifdef __ANDROID__
    char m[PROP_VALUE_MAX] = "";
    __system_property_get("ro.product.model", m);
    return m[0] ? m : "Android";
#else
    psp_plat::net_init();
    char h[128] = "";
    gethostname(h, sizeof h - 1);
    return h;
#endif
}

void run(bool receive) {
    g_ctl.stop = false; g_ctl.go = false; g_found = false;
    const std::string mods = dissidia_mods_dir();
    std::thread([mods, receive] {
        std::string r;
        const auto say = [](const std::string& t) { g_found = t.compare(0, 6, "Found ") == 0; g_prog.set(t); };
        try { r = receive ? dissidia_transfer::get(mods, device_name(), g_ctl, say) : dissidia_transfer::send(mods, g_ctl, say); }
        catch (const std::exception& e) { r = std::string("Not finished\n") + e.what(); }
        g_prog.set(r);
        std::fprintf(stderr, "[TRANSFER] %s\n", r.c_str());
        g_prog.busy.store(false);
    }).detach();
}
bool press(bool receive) {   // again while it runs: send to the phone that was found, or stop
    bool expected = false;
    if (g_prog.busy.compare_exchange_strong(expected, true)) run(receive);
    else if (g_found.exchange(false)) g_ctl.go = true;
    else g_ctl.stop = true;
    return true;
}
void status(unsigned* revision, bool* busy, std::string* text) {
    std::lock_guard<std::mutex> lk(g_prog.mu);
    if (revision) *revision = g_prog.revision;
    if (busy) *busy = g_prog.busy.load();
    if (text) *text = g_prog.text;
}

}  // namespace

// hooks_io.cpp: one row, the PC's or the phone's side
void dissidia_transfer_register() {
#ifdef __ANDROID__
    constexpr bool kReceive = true;
#else
    constexpr bool kReceive = false;
#endif
    static const PspModInstaller inst = {
        kReceive ? "Get Mods from a PC" : "Send Mods to a Phone",
        kReceive ? "Copy the PC's mods over the network\nOn the PC open the game, then Settings > Mods, and choose Send Mods to a Phone. The mod folders that are on there are copied here; "
                   "files that are already the same are not copied again. A mod that is off here stays off. Models made from Dissidia NT come along."
                 : "Copy these mods to an Android device over the network\nOn the phone or handheld open Settings > Mods and choose Get Mods from a PC. The installed mod folders that are on are copied; "
                   "files that are already the same are not copied again. Texture packs and ISO patches are not part of it.",
        nullptr, nullptr,
        +[](const std::string&) { return press(kReceive); },
        status,
        3,
    };
    psp_settings_add_mod_installer(inst);
    // PSPRECOMP_MODS_TRANSFER=send / get (tests, scripts): starts it with the game; the one device found is confirmed by itself
    if (const char* m = ENV_HOT("PSPRECOMP_MODS_TRANSFER"); m && m[0]) {
        press(!std::strcmp(m, "get"));
        std::thread([] { while (g_prog.busy) { if (g_found.exchange(false)) g_ctl.go = true; std::this_thread::sleep_for(std::chrono::milliseconds(100)); } }).detach();
    }
}
#endif
