// games/dissidia/runtime/nt_colours.h: Dissidia NT's other colours of an outfit (<mod>/install/nt_colours.txt, tools/ntmod/colours.py).
//
// A colour is only pictures: those of the outfit's first colour are replaced by its own while it is picked. The game knows nothing of it.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <istream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dissidia {

struct NtColours {
    struct Outfit { std::map<int, std::vector<std::pair<uint64_t, uint64_t>>> pictures; std::map<int, std::vector<uint32_t>> shades; };   // colour -> (instead of, picture); a few of its shades, 0xRRGGBB
    std::map<std::string, Outfit> outfits;                        // "11 six100_1p1": fighter and NT outfit
    std::map<std::pair<int, int>, std::string> worn;              // (fighter, 012's look 1..) -> its outfit
    std::map<int, std::pair<std::string, int>> picked;            // fighter -> an outfit and its colour (2..); the others are in their first

    /// The lines "<fighter> <look> <outfit> <colour> <picture replaced> <picture> <shades>" of one mod; a damaged one is skipped. An added fighter has his code
    /// there (his number is another with other mods): `number` tells it, 0: he is not here.
    void read(std::istream& in, const std::function<int(const std::string&)>& number = {}) {
        for (std::string line; std::getline(in, line);) {
            std::istringstream s(line);
            int fighter = 0, look = 0, colour = 0;
            std::string who, name, from, to, shades;
            if (!(s >> who >> look >> name >> colour >> from >> to >> shades) || colour < 1 || colour > 9) continue;
            if (who.find_first_not_of("0123456789") == std::string::npos) fighter = who.size() < 4 ? std::stoi(who) : 0;
            else if (number) fighter = number(who);
            if (fighter < 1) continue;
            uint64_t a = 0, b = 0;
            if (!hex(from, &a) || !hex(to, &b)) continue;
            const std::string key = std::to_string(fighter) + " " + name;
            Outfit& o = outfits[key];
            worn[{fighter, look}] = key;
            auto& p = o.pictures[colour];
            if (a != b && std::find(p.begin(), p.end(), std::make_pair(a, b)) == p.end()) p.push_back({a, b});
            std::vector<uint32_t> c;
            std::istringstream l(shades);
            for (std::string one; std::getline(l, one, ',');) if (uint64_t v = 0; hex(one, &v)) c.push_back(uint32_t(v));
            o.shades.emplace(colour, c);
        }
    }
    const Outfit* outfit(int fighter, int look) const {
        const auto w = worn.find({fighter, look});
        return w == worn.end() ? nullptr : &outfits.at(w->second);
    }
    int colour(int fighter, int look) const {
        const auto w = worn.find({fighter, look});
        const auto p = picked.find(fighter);
        return w != worn.end() && p != picked.end() && p->second.first == w->second ? p->second.second : 1;
    }
    /// The next colour of the look. False: it was in its last one, and is in its first again.
    bool next(int fighter, int look) {
        const Outfit* o = outfit(fighter, look);
        const int now = colour(fighter, look);
        if (o) if (const auto n = o->pictures.upper_bound(now); n != o->pictures.end()) { picked[fighter] = {worn.at({fighter, look}), n->first}; return true; }
        if (now > 1) picked.erase(fighter);
        return false;
    }
    std::unordered_map<uint64_t, uint64_t> stand_ins() const {
        std::unordered_map<uint64_t, uint64_t> out;
        for (const auto& [f, p] : picked)
            if (const auto o = outfits.find(p.first); o != outfits.end())
                if (const auto c = o->second.pictures.find(p.second); c != o->second.pictures.end()) out.insert(c->second.begin(), c->second.end());
        return out;
    }
    std::string saved() const {                                    // "11 six100_1p1 2,13 sev100_3p1 3"
        std::string out;
        for (const auto& [f, p] : picked) out += (out.empty() ? "" : ",") + p.first + " " + std::to_string(p.second);
        return out;
    }
    void restore(const std::string& text) {                        // (an outfit that is not installed now is kept: its mod may only be off)
        picked.clear();
        std::istringstream l(text);
        for (std::string one; std::getline(l, one, ',');) {
            std::istringstream s(one);
            int fighter = 0, colour = 0;
            std::string name;
            if (s >> fighter >> name >> colour && colour > 1) picked[fighter] = {std::to_string(fighter) + " " + name, colour};
        }
    }

private:
    static bool hex(const std::string& s, uint64_t* v) {
        if (s.empty() || s.size() > 16 || s.find_first_not_of("0123456789abcdef") != std::string::npos) return false;
        *v = std::stoull(s, nullptr, 16);
        return true;
    }
};

}  // namespace dissidia
