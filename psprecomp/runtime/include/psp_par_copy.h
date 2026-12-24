#pragma once
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

/// Copies the parts; a big total (1 MB up) is shared with a few helper threads. Returns when all of it is done.
struct PspCopyPart { void* dst; const void* src; size_t n; };
void psp_par_copy(const PspCopyPart* parts, size_t count);
inline void psp_par_copy(void* dst, const void* src, size_t n) { const PspCopyPart p{dst, src, n}; psp_par_copy(&p, 1); }

/// A vector whose resize() leaves the new elements unset (they are written right after): the triangle lists of a scene.
template <class T> struct PspNoInitAlloc : std::allocator<T> {
    template <class U> struct rebind { using other = PspNoInitAlloc<U>; };
    template <class U> void construct(U* p) { ::new (static_cast<void*>(p)) U; }
    template <class U, class... A> void construct(U* p, A&&... a) { ::new (static_cast<void*>(p)) U(std::forward<A>(a)...); }
};
template <class T> using PspRawVec = std::vector<T, PspNoInitAlloc<T>>;
