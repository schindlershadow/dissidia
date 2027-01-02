// run_winpath.sh: an install folder with letters outside ASCII is the same folder however the wizard spells it (u8path, a plain string, getenv, fopen).
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
namespace fs = std::filesystem;
int main() {
    const std::string wd = fs::u8path("winpath_Jos\xC3\xA9_\xE6\xB5\x8B").u8string();   // as setup_main.cpp keeps the chosen folder
    int bad = 0;
    auto check = [&](bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; };
    auto wide = [](const char* what, auto f) { try { return f(); } catch (const std::exception& e) { std::printf("     %s: %s\n", what, e.what()); return false; } };
    std::error_code ec;
    fs::create_directories(fs::u8path(wd), ec);
    check(wide("path", [&] { return fs::path(wd) == fs::u8path(wd); }), "fs::path(std::string)");
    check(wide("string", [&] { return fs::u8path(wd).string() == wd; }), "path.string()");
    if (std::FILE* f = std::fopen((wd + "/a.txt").c_str(), "wb")) std::fclose(f);
    check(fs::exists(fs::u8path(wd) / "a.txt", ec), "fopen");
    const char* e = std::getenv("WINPATH_DIR");
    check(e && wd == e, "getenv");
    fs::remove_all(fs::u8path(wd), ec);
    return bad != 0;
}
