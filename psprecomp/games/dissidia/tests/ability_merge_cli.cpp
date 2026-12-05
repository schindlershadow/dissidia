// ability_merge_cli BASE_DIR OUT_DIR A.add [B.add ...]: ability_merge.cpp on files laid out as the game's paths
// (BASE_DIR/by_crc/93307c1c.bin, general_archive/main/<lang>/main_lang.bin, text/<lang>/mess_pk_customize_ability_0.bin).
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include "../runtime/ability_merge.h"

static bool rd(const std::string& p, std::vector<uint8_t>* b) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    b->assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}
static void wr(const std::string& p, const std::vector<uint8_t>& b) {
    for (size_t i = p.find('/', 1); i != std::string::npos; i = p.find('/', i + 1)) mkdir(p.substr(0, i).c_str(), 0755);
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), (std::streamsize)b.size());
}
int main(int argc, char** argv) {
    if (argc < 4) return 2;
    const std::string base = argv[1], out = argv[2];
    dissidia::MergeFiles b, o;
    if (!rd(base + "/by_crc/93307c1c.bin", &b.main)) { std::fprintf(stderr, "no base main.bin\n"); return 1; }
    for (const char* g : {"en", "fr", "de", "it", "es", "jp"})
        for (std::string p : {std::string("general_archive/main/") + g + "/main_lang.bin", std::string("text/") + g + "/mess_pk_customize_ability_0.bin"}) {
            std::vector<uint8_t> d;
            if (rd(base + "/" + p, &d)) b.text[p] = d;
        }
    std::vector<dissidia::AbilityAdds> adds;
    for (int i = 3; i < argc; i++) {
        std::string path = argv[i];
        int to = 0;
        if (size_t at = path.find('@'); at != std::string::npos) { to = std::atoi(path.c_str() + at + 1); path.resize(at); }
        std::ifstream f(path);
        std::string txt((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()), err;
        dissidia::AbilityAdds a;
        if (!dissidia::ability_adds_parse(txt, argv[i], &a, &err)) { std::fprintf(stderr, "%s: %s\n", argv[i], err.c_str()); return 1; }
        if (to) dissidia::ability_adds_relocate(&a, to);
        adds.push_back(a);
    }
    std::string log, err;
    if (!dissidia::ability_merge(b, adds, &o, &log, &err)) { std::fprintf(stderr, "merge failed: %s\n", err.c_str()); return 1; }
    std::fputs(log.c_str(), stdout);
    wr(out + "/by_crc/93307c1c.bin", o.main);
    for (auto& kv : o.text) wr(out + "/" + kv.first, kv.second);
    return 0;
}
