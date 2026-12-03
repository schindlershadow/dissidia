// Pinned-operand-order float add / multiply for the VFPU paths (issue #159).
//
// a + b and a * b are commutative for every value except two NaNs: then the result is one operand's NaN, chosen by
// operand ORDER (x86 addss/mulss: the first source; arm64 fadd/fmul: the first operand, a signalling NaN taking
// priority). Compilers treat float add / multiply as commutative and may swap the operands in one compiled copy of an
// op and not in another; on arm64 the interpreter's vscl and an inlined copy did exactly that (2% of random cases with
// NaN inputs differed). So the interpreter (vfpu_ppsspp InterpreterVFPU.cpp: vadd / vmul / vscl), the runtime fast paths
// (psp_vfpu_fast.h) and the recompiler's native VFPU code (vn:: in recomp.h, a copy of these two functions in
// crates/psp-emitter/src/vfpu_native.h: keep them identical) all compute through these, with the order fixed by asm:
// result = first operand a when both are NaN (x86), or as arm64 orders a then b.
#pragma once

namespace psp_fop {

#if defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
static inline float fadd(float a, float b) { float r; __asm__("fadd %s0, %s1, %s2" : "=w"(r) : "w"(a), "w"(b)); return r; }
static inline float fmul(float a, float b) { float r; __asm__("fmul %s0, %s1, %s2" : "=w"(r) : "w"(a), "w"(b)); return r; }
#elif (defined(__x86_64__) || defined(__i386__)) && defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
static inline float fadd(float a, float b) { __asm__("addss %1, %0" : "+x"(a) : "x"(b)); return a; }
static inline float fmul(float a, float b) { __asm__("mulss %1, %0" : "+x"(a) : "x"(b)); return a; }
#else
static inline float fadd(float a, float b) { return a + b; }
static inline float fmul(float a, float b) { return a * b; }
#endif

}  // namespace psp_fop
