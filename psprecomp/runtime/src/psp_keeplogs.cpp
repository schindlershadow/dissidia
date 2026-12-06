// Keep All Logs: gzip the previous run's log into logs/ (see psp_keeplogs.h).
#include "psp_keeplogs.h"

#include <zlib.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <thread>
#include <sys/stat.h>

namespace fs = std::filesystem;

namespace {
const char* const kPrev = "prev_run.log";
const char* const kDir = "logs";

bool gzip_file(const fs::path& src, const fs::path& dst) {
    std::FILE* in = std::fopen(src.string().c_str(), "rb");
    if (!in) return false;
    gzFile out = gzopen(dst.string().c_str(), "wb6");
    if (!out) { std::fclose(in); return false; }
    char buf[1 << 16];
    bool ok = true;
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, in)) > 0)
        if (gzwrite(out, buf, unsigned(n)) != int(n)) { ok = false; break; }
    std::fclose(in);
    if (gzclose(out) != Z_OK) ok = false;
    return ok;
}

void archive_prev() {
    struct stat sb;
    if (stat(kPrev, &sb) != 0 || sb.st_size <= 0) return;
    char name[64];
    std::tm tmv{};
    const time_t mt = sb.st_mtime;
#ifdef _WIN32
    localtime_s(&tmv, &mt);
#else
    localtime_r(&mt, &tmv);
#endif
    std::strftime(name, sizeof name, "run_%Y%m%d_%H%M%S.log.gz", &tmv);
    std::error_code ec;
    fs::create_directories(kDir, ec);
    const fs::path dst = fs::path(kDir) / name;
    if (fs::exists(dst, ec)) return;   // this run was archived by an earlier start (a start that died at once leaves prev_run.log alone)
    const fs::path tmp = fs::path(kDir) / (std::string(name) + ".tmp");
    if (!gzip_file(kPrev, tmp)) { fs::remove(tmp, ec); std::fprintf(stderr, "[KEEPLOGS] could not archive %s\n", kPrev); return; }
    fs::rename(tmp, dst, ec);
    if (ec) { fs::remove(tmp, ec); return; }
    std::fprintf(stderr, "[KEEPLOGS] kept %s as %s (%lld bytes)\n", kPrev, dst.generic_string().c_str(), (long long)sb.st_size);
}
}  // namespace

void psp_keeplogs_archive_async() {
    try { std::thread([] { archive_prev(); }).detach(); } catch (...) {}
}

uint64_t psp_keeplogs_size() {
    static uint64_t cached = 0;
    static std::chrono::steady_clock::time_point at{};
    const auto now = std::chrono::steady_clock::now();
    if (at != std::chrono::steady_clock::time_point{} && now - at < std::chrono::seconds(3)) return cached;
    uint64_t total = 0;
    std::error_code ec;
    for (fs::directory_iterator it(kDir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        if (it->is_regular_file(e2)) { const auto s = it->file_size(e2); if (!e2) total += s; }
    }
    cached = total; at = now;
    return total;
}
