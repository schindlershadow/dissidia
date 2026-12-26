// share: one driver draws a pattern into a shareable picture, the other reads it back. Which layouts do they agree on?
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#define CK(x) do { VkResult r_ = (x); if (r_) { printf("  %s = %d\n", #x, r_); return 1; } } while (0)
typedef struct { PFN_vkGetInstanceProcAddr gi; VkInstance in; VkPhysicalDevice pd; VkDevice d; VkQueue q; VkCommandPool cp; VkPhysicalDeviceMemoryProperties mp; char name[256]; } D;
#define I(D_, n) ((PFN_##n)(D_)->gi((D_)->in, #n))
#define F(D_, n) ((PFN_##n)I(D_, vkGetDeviceProcAddr)((D_)->d, #n))
static int open_dev(D* o, PFN_vkGetInstanceProcAddr gi) {
    memset(o, 0, sizeof *o); o->gi = gi;
    VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, 0, "share", 1, "share", 1, VK_API_VERSION_1_1};
    VkInstanceCreateInfo ci = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, 0, 0, &ai};
    CK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ci, 0, &o->in));
    uint32_t n = 1; I(o, vkEnumeratePhysicalDevices)(o->in, &n, &o->pd);
    VkPhysicalDeviceProperties p; I(o, vkGetPhysicalDeviceProperties)(o->pd, &p); strcpy(o->name, p.deviceName); I(o, vkGetPhysicalDeviceMemoryProperties)(o->pd, &o->mp);
    float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, 0, 0, 0, 1, &pr};
    const char* ex[] = {"VK_KHR_external_memory_fd"};
    VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, 0, 0, 1, &qi, 0, 0, 1, ex};
    CK(I(o, vkCreateDevice)(o->pd, &di, 0, &o->d)); F(o, vkGetDeviceQueue)(o->d, 0, 0, &o->q);
    VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, 0, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, 0}; CK(F(o, vkCreateCommandPool)(o->d, &pi, 0, &o->cp));
    return 0;
}
static uint32_t mt(D* o, uint32_t bits, uint32_t want) { for (uint32_t i = 0; i < o->mp.memoryTypeCount; i++) if ((bits >> i & 1) && (o->mp.memoryTypes[i].propertyFlags & want) == want) return i; return 0; }
typedef struct { uint32_t w, h, l; VkFormat f; VkImageUsageFlags u; VkImageCreateFlags fl; } P;
static int image(D* o, P p, VkImage* im, VkMemoryRequirements* rq) {
    VkExternalMemoryImageCreateInfo e = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, 0, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT};
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &e, p.fl, VK_IMAGE_TYPE_2D, p.f, {p.w, p.h, 1}, 1, p.l, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, p.u};
    CK(F(o, vkCreateImage)(o->d, &ci, 0, im)); F(o, vkGetImageMemoryRequirements)(o->d, *im, rq); return 0;
}
static int copy(D* o, P p, VkImage im, VkBuffer b, int write) {
    VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, o->cp, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1}; VkCommandBuffer c; CK(F(o, vkAllocateCommandBuffers)(o->d, &ai, &c));
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; F(o, vkBeginCommandBuffer)(c, &bi);
    VkImageMemoryBarrier m = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, 0, 0, VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT, write ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
        write ? VK_QUEUE_FAMILY_IGNORED : VK_QUEUE_FAMILY_EXTERNAL, write ? VK_QUEUE_FAMILY_IGNORED : 0, im, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, p.l}};
    F(o, vkCmdPipelineBarrier)(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &m);
    VkBufferImageCopy r = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, p.l}, {0}, {p.w, p.h, 1}};
    if (write) F(o, vkCmdCopyBufferToImage)(c, b, im, VK_IMAGE_LAYOUT_GENERAL, 1, &r); else F(o, vkCmdCopyImageToBuffer)(c, im, VK_IMAGE_LAYOUT_GENERAL, b, 1, &r);
    if (write) { m.oldLayout = VK_IMAGE_LAYOUT_GENERAL; m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.srcQueueFamilyIndex = 0; m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
        F(o, vkCmdPipelineBarrier)(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &m); }
    F(o, vkEndCommandBuffer)(c); VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, 0, 0, 0, 0, 1, &c}; CK(F(o, vkQueueSubmit)(o->q, 1, &si, 0)); CK(F(o, vkQueueWaitIdle)(o->q)); return 0;
}
static int buffer(D* o, size_t n, VkBuffer* b, uint32_t** map) {
    VkBufferCreateInfo ci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, 0, 0, n, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT}; CK(F(o, vkCreateBuffer)(o->d, &ci, 0, b));
    VkMemoryRequirements r; F(o, vkGetBufferMemoryRequirements)(o->d, *b, &r); VkDeviceMemory m;
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0, r.size, mt(o, r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    CK(F(o, vkAllocateMemory)(o->d, &ai, 0, &m)); CK(F(o, vkBindBufferMemory)(o->d, *b, m, 0)); CK(F(o, vkMapMemory)(o->d, m, 0, n, 0, (void**)map)); return 0;
}
static uint32_t pat(uint32_t i, uint32_t x, uint32_t y, uint32_t l) { return i & 1 ? (x * 2654435761u ^ y * 40503u * 65537u ^ l * 77777777u) : ((x / 32 + y / 32) & 1 ? 0xffffffffu : 0xff0000ffu + (l << 16)); }
static int share(D* a, D* b, P p, int which) {   // a writes, b reads
    VkImage ia, ib; VkMemoryRequirements ra, rb; if (image(a, p, &ia, &ra) || image(b, p, &ib, &rb)) return 1;
    VkMemoryDedicatedAllocateInfo de = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, 0, ia, 0};
    VkExportMemoryAllocateInfo ex = {VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, &de, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT};
    size_t sz = ra.size > rb.size ? ra.size : rb.size; VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &ex, sz, mt(a, ra.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    VkDeviceMemory ma, mb; CK(F(a, vkAllocateMemory)(a->d, &ai, 0, &ma)); CK(F(a, vkBindImageMemory)(a->d, ia, ma, 0));
    VkMemoryGetFdInfoKHR gf = {VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR, 0, ma, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT}; int fd = -1; CK(F(a, vkGetMemoryFdKHR)(a->d, &gf, &fd));
    VkMemoryDedicatedAllocateInfo db = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, 0, ib, 0};
    VkImportMemoryFdInfoKHR imf = {VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR, &db, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT, fd};
    VkMemoryAllocateInfo bi = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &imf, sz, mt(b, rb.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)}; CK(F(b, vkAllocateMemory)(b->d, &bi, 0, &mb)); CK(F(b, vkBindImageMemory)(b->d, ib, mb, 0));
    size_t n = (size_t)p.w * p.h * p.l; VkBuffer ba, bb; uint32_t *pa, *pb; if (buffer(a, n * 4, &ba, &pa) || buffer(b, n * 4, &bb, &pb)) return 1;
    for (size_t i = 0; i < n; i++) pa[i] = pat(which, i % p.w, i / p.w % p.h, i / ((size_t)p.w * p.h));
    memset(pb, 0x55, n * 4); if (copy(a, p, ia, ba, 1) || copy(b, p, ib, bb, 0)) return 1;
    size_t ok = 0; for (size_t i = 0; i < n; i++) ok += pa[i] == pb[i];
    printf("  %.10s -> %.10s  pattern %d: %.2f %% right (sizes %zu / %zu)\n", a->name, b->name, which, 100.0 * ok / n, (size_t)ra.size, (size_t)rb.size); return 0;
}

// d writes the pattern into its own shareable picture; t sees the bytes as a plain buffer
static int raw(D* a, D* t, P p, int solid, uint8_t** out, size_t* len) {
    VkImage ia; VkMemoryRequirements ra; if (image(a, p, &ia, &ra)) return 1;
    VkMemoryDedicatedAllocateInfo de = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, 0, ia, 0}; VkExportMemoryAllocateInfo ex = {VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, &de, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT};
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &ex, ra.size, mt(a, ra.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)}; VkDeviceMemory ma, mb;
    CK(F(a, vkAllocateMemory)(a->d, &ai, 0, &ma)); CK(F(a, vkBindImageMemory)(a->d, ia, ma, 0));
    VkMemoryGetFdInfoKHR gf = {VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR, 0, ma, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT}; int fd = -1; CK(F(a, vkGetMemoryFdKHR)(a->d, &gf, &fd));
    size_t n = (size_t)p.w * p.h * p.l, L = (size_t)lseek(fd, 0, SEEK_END); VkBuffer ba, bb, bi; uint32_t *pa, *pb; if (buffer(a, n * 4, &ba, &pa)) return 1;
    for (size_t i = 0; i < n; i++) pa[i] = solid ? 0xff336699u : pat(1, i % p.w, i / p.w % p.h, i / ((size_t)p.w * p.h));
    if (copy(a, p, ia, ba, 1)) return 1;
    size_t R = L & ~(size_t)3; if (buffer(t, R, &bb, &pb)) return 1; memset(pb, 0x55, R);
    VkExternalMemoryBufferCreateInfo e = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO, 0, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT}; VkBufferCreateInfo ci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, &e, 0, R, VK_BUFFER_USAGE_TRANSFER_SRC_BIT}; CK(F(t, vkCreateBuffer)(t->d, &ci, 0, &bi));
    VkImportMemoryFdInfoKHR imf = {VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR, 0, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT, fd}; VkMemoryAllocateInfo ii = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &imf, L, 0}; CK(F(t, vkAllocateMemory)(t->d, &ii, 0, &mb)); CK(F(t, vkBindBufferMemory)(t->d, bi, mb, 0));
    VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, t->cp, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1}; VkCommandBuffer c; CK(F(t, vkAllocateCommandBuffers)(t->d, &ca, &c));
    VkCommandBufferBeginInfo b0 = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; F(t, vkBeginCommandBuffer)(c, &b0); VkBufferCopy r = {0, 0, R}; F(t, vkCmdCopyBuffer)(c, bi, bb, 1, &r); F(t, vkEndCommandBuffer)(c);
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, 0, 0, 0, 0, 1, &c}; CK(F(t, vkQueueSubmit)(t->q, 1, &si, 0)); CK(F(t, vkQueueWaitIdle)(t->q));
    printf("%s %ux%u: wants %zu, fd %zu\n", a->name, p.w, p.h, (size_t)ra.size, L); *out = (uint8_t*)pb; *len = R; return 0;
}

// as in the game: q makes the picture, t draws into it, q shows it
static int trip(D* q, D* t, P p, int which) {
    VkImage iq, it; VkMemoryRequirements rq, rt; if (image(q, p, &iq, &rq) || image(t, p, &it, &rt)) return 1;
    VkMemoryDedicatedAllocateInfo de = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, 0, iq, 0}; VkExportMemoryAllocateInfo ex = {VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, &de, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT};
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &ex, rq.size, mt(q, rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)}; VkDeviceMemory mq, mm;
    CK(F(q, vkAllocateMemory)(q->d, &ai, 0, &mq)); CK(F(q, vkBindImageMemory)(q->d, iq, mq, 0));
    VkMemoryGetFdInfoKHR gf = {VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR, 0, mq, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT}; int fd = -1; CK(F(q, vkGetMemoryFdKHR)(q->d, &gf, &fd));
    VkMemoryDedicatedAllocateInfo dt = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, 0, it, 0}; VkImportMemoryFdInfoKHR imf = {VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR, &dt, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT, fd};
    VkMemoryAllocateInfo bi = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &imf, rq.size, mt(t, rt.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)}; CK(F(t, vkAllocateMemory)(t->d, &bi, 0, &mm)); CK(F(t, vkBindImageMemory)(t->d, it, mm, 0));
    size_t n = (size_t)p.w * p.h * p.l; VkBuffer ba, bb; uint32_t *pa, *pb; if (buffer(t, n * 4, &ba, &pa) || buffer(q, n * 4, &bb, &pb)) return 1;
    for (size_t i = 0; i < n; i++) pa[i] = pat(which, i % p.w, i / p.w % p.h, i / ((size_t)p.w * p.h));
    memset(pb, 0x55, n * 4); if (copy(t, p, it, ba, 1) || copy(q, p, iq, bb, 0)) return 1;
    size_t ok = 0; for (size_t i = 0; i < n; i++) ok += pa[i] == pb[i];
    printf("  round trip pattern %d: %.2f %% right (sizes %zu / %zu)\n", which, 100.0 * ok / n, (size_t)rq.size, (size_t)rt.size); return 0;
}
int main(int c, char** v) {
    void* s = dlopen("libvulkan.so", RTLD_NOW); D q, t; if (!s || open_dev(&q, (PFN_vkGetInstanceProcAddr)dlsym(s, "vkGetInstanceProcAddr"))) { printf("no system driver %s\n", dlerror()); return 1; }
    void* h = dlopen(v[1], RTLD_NOW); if (!h) { printf("%s\n", dlerror()); return 1; }
    // hwvulkan: HMI -> methods->open() gives the device with vkGetInstanceProcAddr
    struct { uint32_t tag; uint16_t mv, hv; const char *id, *nm, *au; struct { int (*open)(void*, const char*, void**); }* me; }* hmi = dlsym(h, "HMI");
    struct { uint32_t tag, ver; void* mod; uint64_t res[12]; int (*close)(void*); void *eie, *ci; PFN_vkGetInstanceProcAddr gi; }* hd = 0;
    if (hmi->me->open(hmi, "vk0", (void**)&hd)) { printf("no hwvulkan device\n"); return 1; }
    if (open_dev(&t, hd->gi)) return 1; printf("system: %s, other: %s\n", q.name, t.name);
    const VkImageUsageFlags u = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (c > 2) { P p = {256, 256, 1, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0};
        for (int k = 0; k < 4; k++) { uint8_t* o; size_t L; if (raw(k & 1 ? &t : &q, &t, p, k >> 1, &o, &L)) return 1; char f[64]; snprintf(f, 64, "/data/local/tmp/raw%d.bin", k); FILE* w = fopen(f, "wb"); fwrite(o, 1, L, w); fclose(w); }
        return 0; }
    P ps[] = {{1680, 1760, 2, VK_FORMAT_R8G8B8A8_SRGB, u, 0}, {1680, 1760, 2, VK_FORMAT_R8G8B8A8_SRGB, u, VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT}, {1440, 816, 1, VK_FORMAT_R8G8B8A8_SRGB, u, 0}, {1440, 816, 1, VK_FORMAT_R8G8B8A8_SRGB, u, VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT}, {256, 256, 1, VK_FORMAT_R8G8B8A8_SRGB, u, 0}, {1024, 1024, 2, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | 3, 0}, {4200, 2200, 2, VK_FORMAT_R8G8B8A8_SRGB, u, 0}, {2880, 1632, 1, VK_FORMAT_R8G8B8A8_SRGB, u, 0}, {450, 120, 1, VK_FORMAT_R8G8B8A8_SRGB, u, 0}};
    for (unsigned i = 0; i < sizeof ps / sizeof *ps; i++) { printf("%ux%u x%u flags %x\n", ps[i].w, ps[i].h, ps[i].l, ps[i].fl); for (int w = 0; w < 2; w++) { share(&q, &t, ps[i], w); trip(&q, &t, ps[i], w); } share(&t, &t, ps[i], 1); share(&q, &q, ps[i], 1); }
}
