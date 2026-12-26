#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

/// Copies the parts; a big total (1 MB up) is shared with a few helper threads. Returns when all of it is done.
/// add: the part is a list of uint32 (vertex numbers), and this is added to each of them.
struct PspCopyPart { void* dst; const void* src; size_t n; uint32_t add = 0; };
void psp_par_copy(const PspCopyPart* parts, size_t count);
inline void psp_par_copy(void* dst, const void* src, size_t n) { const PspCopyPart p{dst, src, n}; psp_par_copy(&p, 1); }

/// fn(ctx, 0) .. fn(ctx, count - 1), shared between the calling thread and the same helpers. Returns when all of it is done.
void psp_par_for(size_t count, void (*fn)(void* ctx, size_t i), void* ctx);

/// Some indexed triangles of a scene: nv vertices, three numbers into them per triangle. The memory stays the maker's.
struct PspTriPart {
    const float* v; uint32_t nv;
    const uint32_t* ix; uint32_t nt;
    const uint32_t* col;   // one RGBA8 per triangle, or null
    uint64_t sig;          // a hash of ix: the same value = the same triangles of the same vertices
    const float* was = nullptr;   // recorded for replay: v on the frame before (null: they stand still)
};

/// A vector whose resize() leaves the new elements unset (they are written right after): the triangle lists of a scene.
template <class T> struct PspNoInitAlloc : std::allocator<T> {
    template <class U> struct rebind { using other = PspNoInitAlloc<U>; };
    template <class U> void construct(U* p) { ::new (static_cast<void*>(p)) U; }
    template <class U, class... A> void construct(U* p, A&&... a) { ::new (static_cast<void*>(p)) U(std::forward<A>(a)...); }
};
template <class T> using PspRawVec = std::vector<T, PspNoInitAlloc<T>>;
