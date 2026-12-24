// games/dissidia/runtime/skin_share.cpp - see skin_share.h.
#include "skin_share.h"
#include "ability_merge.h"
#include "package_mods.h"
#include "skin_model.h"
#include "skins.h"

#include "hle/psp_hle_adhoc.h"

#include <chrono>
#include <cstring>
#include <deque>
#include <mutex>

std::string dissidia_package_dir();   // hooks_io.cpp
namespace psp_cloud { std::string sha256_hex(const std::vector<uint8_t>& data); }

namespace {
using namespace dissidia_skins;

std::mutex g_in_mu;     // the queue only: the network thread never waits for a model check
std::deque<std::pair<Mac, Bytes>> g_in;
std::mutex g_mu;        // g_net and g_out
SkinNet g_net;
std::vector<std::pair<Mac, Bytes>> g_out;

int64_t now_us() { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

bool disc_model(int fighter, Bytes* out, std::vector<int>* hit_bones) {   // the disc's first costume of a fighter
    static RetailRows rows;
    const std::string dir = dissidia_package_dir();
    if (rows.empty()) {
        Bytes main;
        if (!dissidia::read_asset(dir, "", "general_archive/main/main.bin", &main)) return false;
        rows = retail_rows(dissidia::main_bin_objentry(main));
    }
    const auto r = rows.find(fighter);
    Bytes objx;
    if (r == rows.end() || !dissidia::read_asset(dir, "", "obj/p_" + row_code(r->second) + "_1p.gmo", out) || !dissidia::read_asset(dir, "", row_objx(r->second), &objx)) return false;
    *hit_bones = skin_hit_bones(objx, *out);
    return true;
}

void setup() {   // g_mu held
    if (g_net.send) return;
    g_net.send = [](const Mac& m, Bytes b) { g_out.emplace_back(m, std::move(b)); };
    g_net.retail = disc_model;
    g_net.sha256 = [](const Bytes& b) { Sha s{}; const std::string h = psp_cloud::sha256_hex(b); for (size_t i = 0; i < 32 && 2 * i + 1 < h.size(); i++) s[i] = uint8_t(std::stoi(h.substr(2 * i, 2), nullptr, 16)); return s; };
}
}  // namespace

bool dissidia_skin_side(const uint8_t mac[6], const uint8_t* data, size_t len) {
    if (!len || !std::strchr("SsdK", data[0]) || !data[0]) return false;
    Mac m;
    std::memcpy(m.data(), mac, 6);
    std::lock_guard<std::mutex> lk(g_in_mu);
    if (g_in.size() < 1024) g_in.emplace_back(m, Bytes(data, data + len));   // (a flood: drop; a lost piece is asked for again)
    return true;
}

void dissidia_skin_worker(const std::vector<Mac>& group) {
    std::deque<std::pair<Mac, Bytes>> in;
    { std::lock_guard<std::mutex> lk(g_in_mu); in.swap(g_in); }
    std::vector<std::pair<Mac, Bytes>> out;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        setup();
        const int64_t t = now_us();
        for (const auto& [m, b] : in) g_net.on_message(m, b.data(), b.size(), t);
        g_net.tick(group, t);
        out.swap(g_out);
    }
    for (const auto& [m, b] : out) psp_adhoc_side_send(m.data(), b.data(), b.size());
}
