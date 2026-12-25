// Host test for runtime/model_anims.cpp with small made-up files. tests/run_model_anims_test.sh runs it.
// With arguments (model donor out): writes the merged file, to compare real ones.
#include "../runtime/model_anims.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

using Bytes = std::vector<uint8_t>;
static int g_fail = 0;
static void check(const char* what, bool ok) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); g_fail += !ok; }

static Bytes chunk(uint16_t type, const std::string& name, const Bytes& body) {
    std::string n = name + '\0';
    while (n.size() % 4) n += '\0';
    const uint16_t head = static_cast<uint16_t>(16 + n.size());
    const uint32_t size = static_cast<uint32_t>(head + body.size()), h32 = head;
    Bytes o(size);
    std::memcpy(&o[0], &type, 2); std::memcpy(&o[2], &head, 2); std::memcpy(&o[4], &size, 4);
    std::memcpy(&o[8], &h32, 4); std::memcpy(&o[12], &h32, 4); std::memcpy(&o[16], n.data(), n.size());
    if (!body.empty()) std::memcpy(&o[head], body.data(), body.size());
    return o;
}
static Bytes operator+(Bytes a, const Bytes& b) { a.insert(a.end(), b.begin(), b.end()); return a; }
static Bytes gmo(const Bytes& anims, const std::string& bone, const Bytes& mesh) {
    const Bytes bones = chunk(4, "root", {}) + chunk(4, bone, {});      // both blocks list them
    return Bytes(16, 'M') + chunk(2, "", chunk(3, "_000A", bones + anims) + chunk(3, "model-0", bones + chunk(5, "body", mesh)));
}
static Bytes read(const char* p) { std::ifstream f(p, std::ios::binary); return Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); }

int main(int argc, char** argv) {
    std::string why;
    if (argc == 4) {
        const Bytes o = dissidia::model_with_anims(read(argv[1]), read(argv[2]), &why);
        std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<const char*>(o.data()), static_cast<std::streamsize>(o.size()));
        std::printf("%zu bytes %s\n", o.size(), why.c_str());
        return o.empty();
    }
    const Bytes walk = chunk(11, "_100A", {1, 2, 3, 4}), lance = chunk(11, "_600A_d1b", {5, 6, 7, 8});
    const Bytes hd = gmo(walk, "arm", {9, 9, 9, 9, 9, 9, 9, 9}), moves = gmo(walk + lance, "arm", {1, 1, 1, 1});
    check("the HD mesh with the other mod's animations", dissidia::model_with_anims(hd, moves, &why) == gmo(walk + lance, "arm", {9, 9, 9, 9, 9, 9, 9, 9}) && why.empty());
    check("the same animations: nothing to do, no complaint", dissidia::model_with_anims(hd, gmo(walk, "arm", {1, 1, 1, 1}), &why).empty() && why.empty());
    check("another skeleton: refused", dissidia::model_with_anims(hd, gmo(walk + lance, "leg", {1, 1, 1, 1}), &why).empty() && !why.empty());
    bool quiet = true;
    for (size_t n = 0; n < moves.size(); n++) quiet &= dissidia::model_with_anims(hd, Bytes(moves.begin(), moves.begin() + static_cast<std::ptrdiff_t>(n)), &why).empty() && !why.empty();
    check("a file cut off anywhere: refused", quiet);
    std::printf("%s (test_model_anims)\n", g_fail ? "FAILED" : "ok");
    return g_fail != 0;
}
