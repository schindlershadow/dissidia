#include "hle/psp_hle.h"
#include "hle/psp_hle_kernel.h"
#include "psp_scheduler.h"
#include "psp_memory.h"
#include "recomp.h"

#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <memory>

// As the event flags (psp_hle_kernel_eventflag.cpp): the table has its own lock, a user of a mutex holds a reference.
static std::mutex g_mutexes_mtx;
static std::unordered_map<int, std::shared_ptr<PspMutex>> g_mutexes;   // guarded by g_mutexes_mtx

static std::shared_ptr<PspMutex> find_mutex(int uid) {
    std::lock_guard<std::mutex> lk(g_mutexes_mtx);
    auto it = g_mutexes.find(uid);
    return it == g_mutexes.end() ? nullptr : it->second;
}

// ---- HLE Functions ----

static void hle_sceKernelCreateMutex(
    uint8_t* rdram, recomp_context* ctx
) {
    uint32_t name_ptr = static_cast<uint32_t>(ctx->r[4]);
    int32_t attr = ctx->r[5];
    int32_t init_count = ctx->r[6];

    (void)attr;

    auto mtx = std::make_shared<PspMutex>();
    mtx->uid = psp_next_uid();
    mtx->lock_count = init_count;
    mtx->owner_thid = (init_count > 0) ? 0 : -1;
    std::memset(mtx->name, 0, sizeof(mtx->name));

    if (name_ptr != 0) {
        const char* name = reinterpret_cast<const char*>(
            rdram + psp_off(name_ptr));
        std::strncpy(mtx->name, name, sizeof(mtx->name) - 1);
    }

    int uid = mtx->uid;
    {
        std::lock_guard<std::mutex> lk(g_mutexes_mtx);
        g_mutexes[uid] = std::move(mtx);
    }

    ctx->r[2] = uid;
}

static void hle_sceKernelDeleteMutex(
    uint8_t* rdram, recomp_context* ctx
) {
    int uid = ctx->r[4];
    std::shared_ptr<PspMutex> m;
    {
        std::lock_guard<std::mutex> lk(g_mutexes_mtx);
        auto it = g_mutexes.find(uid);
        if (it != g_mutexes.end()) { m = std::move(it->second); g_mutexes.erase(it); }
    }
    if (m) {   // the PSP wakes the waiters with WAIT_DELETE
        std::lock_guard<std::mutex> lock(m->mtx);
        m->deleted = true;
        m->cv.notify_all();
    }
    ctx->r[2] = SCE_OK;
    (void)rdram;
}

static void hle_sceKernelLockMutex(
    uint8_t* rdram, recomp_context* ctx
) {
    int uid = ctx->r[4];
    int32_t count = ctx->r[5];

    sched_yield_point();

    const std::shared_ptr<PspMutex> m = find_mutex(uid);
    if (!m) {
        ctx->r[2] = SCE_KERNEL_ERROR_MUTEX_NOT_FOUND;
        (void)rdram;
        return;
    }

    std::unique_lock<std::mutex> lock(m->mtx);

    PspThread* t = psp_get_current_thread();
    int my_thid = t ? t->id : 0;

    m->cv.wait(lock, [&] {
        return m->deleted || m->owner_thid == -1 || m->owner_thid == my_thid;
    });
    if (m->deleted) {
        ctx->r[2] = SCE_KERNEL_ERROR_WAIT_DELETE;
        return;
    }

    m->owner_thid = my_thid;
    m->lock_count += count;
    ctx->r[2] = SCE_OK;
    (void)rdram;
}

static void hle_sceKernelLockMutexCB(
    uint8_t* rdram, recomp_context* ctx
) {
    psp_kernel_check_callbacks(rdram, ctx);
    hle_sceKernelLockMutex(rdram, ctx);
}

static void hle_sceKernelUnlockMutex(
    uint8_t* rdram, recomp_context* ctx
) {
    int uid = ctx->r[4];
    int32_t count = ctx->r[5];

    const std::shared_ptr<PspMutex> m = find_mutex(uid);
    if (!m) {
        ctx->r[2] = SCE_KERNEL_ERROR_MUTEX_NOT_FOUND;
        (void)rdram;
        return;
    }

    std::unique_lock<std::mutex> lock(m->mtx);

    m->lock_count -= count;
    if (m->lock_count <= 0) {
        m->lock_count = 0;
        m->owner_thid = -1;
        m->cv.notify_one();
    }
    ctx->r[2] = SCE_OK;
    (void)rdram;
}

static void hle_sceKernelTryLockMutex(
    uint8_t* rdram, recomp_context* ctx
) {
    int uid = ctx->r[4];
    int32_t count = ctx->r[5];

    const std::shared_ptr<PspMutex> m = find_mutex(uid);
    if (!m) {
        ctx->r[2] = SCE_KERNEL_ERROR_MUTEX_NOT_FOUND;
        (void)rdram;
        return;
    }

    std::unique_lock<std::mutex> lock(m->mtx);

    PspThread* t = psp_get_current_thread();
    int my_thid = t ? t->id : 0;

    if (m->owner_thid == -1 || m->owner_thid == my_thid) {
        m->owner_thid = my_thid;
        m->lock_count += count;
        ctx->r[2] = SCE_OK;
    } else {
        ctx->r[2] = SCE_KERNEL_ERROR_WAIT_TIMEOUT;
    }
    (void)rdram;
}

// ---- Registration ----

void psp_hle_register_kernel_mutex() {
    psp_hle_register("sceKernelCreateMutex",
                      hle_sceKernelCreateMutex);
    psp_hle_register("sceKernelDeleteMutex",
                      hle_sceKernelDeleteMutex);
    psp_hle_register("sceKernelLockMutex",
                      hle_sceKernelLockMutex);
    psp_hle_register("sceKernelLockMutexCB",
                      hle_sceKernelLockMutexCB);
    psp_hle_register("sceKernelUnlockMutex",
                      hle_sceKernelUnlockMutex);
    psp_hle_register("sceKernelTryLockMutex",
                      hle_sceKernelTryLockMutex);
}
