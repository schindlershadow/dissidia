// The charIds extras_merge.cpp hands out (one plan a process, so a child for each case): a fighter of the online list has the number of the list, and nobody else gets it. Run: tests/run_extras_slots_test.sh
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sys/wait.h>
#include <unistd.h>
#include "../runtime/extras_merge.h"

static std::string g_mods;
static std::vector<std::string> g_roots;
std::string dissidia_mods_dir() { return g_mods; }
std::vector<std::string> dissidia_mod_roots() { return g_roots; }
const std::map<std::string, int>& dissidia_listed_charids() { static const std::map<std::string, int> m{{"nct200", 35}}; return m; }

static bool plans(const char* what, std::vector<std::pair<std::string, std::string>> folders, const char* slots, std::map<std::string, int> want) {   // folders {folder, code}, a guest's under .guests/
    std::fflush(stdout);
    if (const pid_t pid = fork()) { int st = 1; waitpid(pid, &st, 0); std::printf("%s %s\n", st ? "FAIL" : "ok", what); return st == 0; }
    char t[] = "/tmp/extras_slots_XXXXXX";
    g_mods = mkdtemp(t);
    if (*slots) std::ofstream(g_mods + "/.slots.json") << slots;
    std::system(("mkdir -p " + g_mods + "/.guests").c_str());
    for (const auto& f : folders) {
        g_roots.push_back(g_mods + "/" + f.first + "/install");
        std::system(("mkdir -p " + g_roots.back()).c_str());
        std::ofstream(g_roots.back() + "/roster.txt") << "* " << f.second << " 9\n";
    }
    std::map<std::string, int> got;
    for (const auto& p : dissidia::extras_plan()) got[p.code + (p.guest ? "?" : "")] = p.charId;
    for (const auto& g : got) std::printf("  %s %d", g.first.c_str(), g.second);
    std::printf("\n");
    std::system(("rm -r " + g_mods).c_str());
    std::fflush(stdout);
    _exit(got != want);
}

int main() {
    bool ok = true;
    const std::pair<std::string, std::string> N{"noctis", "nct200"}, R{"rinoa", "rin200"}, A{"a_rinoa", "rin200"}, G{".guests/nct200", "nct200"};
    ok &= plans("Noctis alone", {N}, "", {{"nct200", 35}});
    ok &= plans("Rinoa alone, Noctis as a guest", {R, G}, "", {{"rin200", 36}, {"nct200?", 35}});
    ok &= plans("Rinoa alone, no guest made", {R}, "", {{"rin200", 36}});
    ok &= plans("both", {N, R}, "", {{"nct200", 35}, {"rin200", 36}});
    ok &= plans("both, Rinoa's folder first", {A, N}, "", {{"nct200", 35}, {"rin200", 36}});
    ok &= plans("Rinoa had 35", {R, G}, "{\n  \"rin200\": 35\n}\n", {{"rin200", 36}, {"nct200?", 35}});
    ok &= plans("they had each other's", {N, R}, "{\n  \"nct200\": 36,\n  \"rin200\": 35\n}\n", {{"nct200", 35}, {"rin200", 36}});
    ok &= plans("Noctis is off, his number kept", {R}, "{\n  \"nct200\": 35,\n  \"rin200\": 36\n}\n", {{"rin200", 36}});
    return !ok;
}
