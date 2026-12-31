// sceIoDevctl(dev, cmd, indata, inlen, outdata, outlen): the PSP passes the 5th argument in $t0 (r8), not on the stack.
// The memory stick queries answered through the stack instead: the game read "no memory stick", and whatever address lay at
// sp+16 was overwritten.
#include "../src/hle/psp_hle_io.cpp"
#include <map>
#include <sys/mman.h>

thread_local uint32_t g_last_func_addr = 0;
static std::map<std::string, HleFunc> g_fn;
void psp_hle_register(const char* n, HleFunc f) { g_fn[n] = f; }
void sched_yield_point() {}
void psp_wmark_io(uint32_t, uint32_t) {}
void psp_kernel_run_callback(uint8_t*, recomp_context*, int) {}
void psp_kernel_check_callbacks(uint8_t*, recomp_context*) {}
void psp_kernel_notify_callback(int, int) {}
namespace psp_npdrm { bool is_edat(const uint8_t*, size_t) { return false; } }

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main() {
    uint8_t* R = static_cast<uint8_t*>(mmap(nullptr, PSP_MEM_SIZE, PROT_READ | PROT_WRITE,
                                            MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
    if (R == MAP_FAILED) return 2;
    psp_hle_register_io();
    const uint32_t DEV = 0x09000000, OUT = 0x09000100, SP = 0x09100000, OTHER = 0x09000200;
    struct { const char* dev; uint32_t cmd; } q[] = {{"fatms0:", 0x02425823}, {"fatms0:", 0x02425824}, {"ms0:", 0x02425823}, {"mscmhc0:", 0x02025806}};
    for (auto& e : q) {
        std::strcpy(reinterpret_cast<char*>(R + psp_off(DEV)), e.dev);
        psp_mem_write<uint32_t>(R, OUT, 0);
        psp_mem_write<uint32_t>(R, OTHER, 0x12345678);
        psp_mem_write<uint32_t>(R, SP + 16, OTHER);   // the caller's own stack: not an argument
        recomp_context c{};
        c.r[4] = int32_t(DEV); c.r[5] = int32_t(e.cmd); c.r[8] = int32_t(OUT); c.r[9] = 4; c.r[29] = int32_t(SP);
        g_fn.at("sceIoDevctl")(R, &c);
        CHECK(c.r[2] == 0);
        CHECK(psp_mem_read<uint32_t>(R, OUT) == 1);
        CHECK(psp_mem_read<uint32_t>(R, OTHER) == 0x12345678);
    }
    std::printf(g_fail ? "test_devctl: %d FAILURES\n" : "test_devctl: all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
