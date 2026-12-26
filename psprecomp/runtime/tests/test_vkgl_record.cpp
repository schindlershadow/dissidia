// vkgl_record.h: everything runs once, in order, with its data, whoever runs it
#include "../src/vk/vkgl_record.h"
#include <cstdio>
#include <cstdlib>
static uint64_t g_next = 0, g_bad = 0;
int main() {
    for (bool threaded : {false, true}) {
        vkgl::Recorder r(threaded); g_next = 0; uint32_t rnd = 1; uint64_t n = 0;
        for (int i = 0; i < 2000000; i++) {
            rnd = rnd * 1664525u + 1013904223u;
            uint32_t extra[64]; const uint32_t k = (rnd >> 8) % 65; for (uint32_t j = 0; j < k; j++) extra[j] = uint32_t(n) + j;
            const uint64_t id = n++;
            r.put([id, k](const void* e) { if (g_next != id) g_bad++; g_next = id + 1; const uint32_t* x = static_cast<const uint32_t*>(e); for (uint32_t j = 0; j < k; j++) if (x[j] != uint32_t(id) + j) g_bad++; }, extra, k * 4);
            if ((rnd >> 16) % 700 == 0) { r.drain(); if (g_next != n) g_bad++; }
        }
        r.drain(); if (g_next != n) g_bad++;
        std::printf("threaded %d: %llu run, %llu wrong\n", threaded, (unsigned long long)g_next, (unsigned long long)g_bad);
    }
    return g_bad ? 1 : 0;
}
