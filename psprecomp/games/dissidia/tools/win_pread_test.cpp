// tagteam_test.py win_pread: pread_ must not move the file position (a peek at a file's first 8 bytes, then a normal read from the start, as sceIoOpen's EDAT check does).
#include "psp_platform.h"
#include <cstdio>
#include <cstring>
#include <thread>
int main() {
    { FILE* f = std::fopen("pread_test.bin", "wb"); for (int i = 0; i < 236; i++) std::fputc(i, f); std::fclose(f); }
    const int fd = _open("pread_test.bin", _O_RDONLY | _O_BINARY);
    unsigned char a[8], b[300];
    const int p = (int)psp_plat::pread_(fd, a, 8, 0), r = _read(fd, b, sizeof b);
    const int q = (int)psp_plat::pread_(fd, a, 8, 236);   // at the end: 0
    _lseek(fd, 100, SEEK_SET);
    std::thread t[4]; for (auto& x : t) x = std::thread([&] { unsigned char c[4]; for (int i = 0; i < 20000; i++) psp_plat::pread_(fd, c, 4, i % 200); });
    for (auto& x : t) x.join();
    const long pos = _lseek(fd, 0, SEEK_CUR);
    std::printf("peek %d, read %d from byte %d, at the end %d, position after threads %ld\n", p, r, r > 0 ? b[0] : -1, q, pos);
    return p == 8 && r == 236 && b[0] == 0 && q == 0 && pos == 100 ? 0 : 1;
}
