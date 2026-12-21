#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
static void dump(void);
// tools/getenv_count.c (test aid, Linux): LD_PRELOAD it to count getenv calls per call site; every 5 s and at exit it writes the top 150 sites
// ("<calls> <name> 0x<offset in its binary>") to $GENV_OUT.<pid>. Built by tagteam_test.py getenv_hot (gcc -shared -fPIC -O2 ... -ldl).
#define N 4096
static struct { void* ra; unsigned long c; char n[56]; } T[N]; static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static char* (*real)(const char*);
char* getenv(const char* n) {
    if (!real) real = dlsym(RTLD_NEXT, "getenv");
    void* ra = __builtin_return_address(0);
    unsigned h = ((unsigned long)ra >> 2) % N;
    pthread_mutex_lock(&mu);
    for (int k = 0; k < N; k++) { unsigned i = (h + k) % N; if (T[i].ra == ra) { T[i].c++; break; } if (!T[i].ra) { T[i].ra = ra; T[i].c = 1; strncpy(T[i].n, n ? n : "?", 55); break; } }
    static time_t last; time_t now = time(0); int d = 0; if (now - last >= 5) { last = now; d = 1; }
    pthread_mutex_unlock(&mu);
    if (d) dump();
    return real(n);
}
static int cmp(const void* a, const void* b) { unsigned long x = *(unsigned long*)((char*)a + 8), y = *(unsigned long*)((char*)b + 8); return x < y ? 1 : x > y ? -1 : 0; }
__attribute__((destructor)) static void dump(void) {
    static __typeof__(T) C; pthread_mutex_lock(&mu); memcpy(C, T, sizeof T); pthread_mutex_unlock(&mu);
    qsort(C, N, sizeof C[0], cmp); const char* o = real ? real("GENV_OUT") : 0; char fn[256]; snprintf(fn, sizeof fn, "%s.%d", o ? o : "/tmp/genv.txt", (int)getpid()); FILE* f = fopen(fn, "w"); if (!f) return;
    Dl_info d; for (int i = 0; i < 150 && C[i].c; i++) { unsigned long off = 0; if (dladdr(C[i].ra, &d) && d.dli_fbase) off = (unsigned long)C[i].ra - (unsigned long)d.dli_fbase; fprintf(f, "%lu %s 0x%lx\n", C[i].c, C[i].n, off); }
    fclose(f);
}
