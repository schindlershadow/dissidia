// music_merge_cli main.bin main_lang.bin music.add OUT_main OUT_lang: ability_merge.cpp music_merge on files (test_music_merge.py)
#include <cstdio>
#include <fstream>
#include <iterator>
#include "../runtime/ability_merge.h"
static std::string rd(const char* p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()}; }
static void wr(const char* p, const std::vector<uint8_t>& b) { std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), (std::streamsize)b.size()); }
int main(int argc, char** argv) {
    if (argc != 6) return 2;
    const std::string a = rd(argv[1]), l = rd(argv[2]);
    dissidia::MergeFiles f;
    f.main.assign(a.begin(), a.end());
    f.text["general_archive/main/en/main_lang.bin"].assign(l.begin(), l.end());
    std::string log, err;
    const auto in = dissidia::music_merge(&f, dissidia::music_adds_parse(rd(argv[3]), &log), &log, &err);
    std::printf("%s%s%zu added\n", log.c_str(), err.c_str(), in.size());
    wr(argv[4], f.main);
    wr(argv[5], f.text["general_archive/main/en/main_lang.bin"]);
}
