/*
 * CLDiffRT - Runtime-Dispatched Constantless Difference Cryptography Family
 * (v3.0)
 * Author: angeloxhek, 2026
 *
 * Description:
 *   cldiffrt is the multi-file, runtime-dispatched descendant of the original
 *   single-header Constantless Difference library
 *   (https://github.com/angeloxhek/cldiff). It preserves 100% mathematical
 *   and bit-exact compatibility with the reference cldiff / cldiffv2 /
 *   cldiffv3 streams while moving the choice of the SIMD accelerator OUT of
 *   the library: the host OS or application selects the active backend at
 *   runtime through a tiny pure-C API. The library itself contains ZERO
 *   inline assembly, never includes <cpuid.h> / <intrin.h> and never
 *   probes the CPU on its own (no CPUID), so it stays 100% freestanding.
 *
 * Roles by design:
 *   - cldiff (v1): fast scalar-per-call NON-cryptographic PRNG for
 *     simulations, games, noise and tests where cryptographic strength is
 *     not required. The two-word state transition is an interleaved
 *     counter: a coupled carry chain over the bit layers of both words,
 *     which is a single cycle of length exactly 2^{2w} over the whole
 *     state space for every seed (see PROOF_V1_CYCLE.md).
 *   - cldiffv2: high-throughput block SIMD-oriented cryptographic PRNG for
 *     streaming large volumes, keystreams, encryption and hashing. The
 *     block layout is fixed at 16 lanes in every build, so the output
 *     stream is identical for scalar, SSE2, AVX2 and AVX-512 targets, and
 *     every output word carries a mandatory feed-forward XOR with a word
 *     derived once per block from the common header state. cldhashrt runs
 *     on this same generator.
 *   - cldiffv3: scalar-per-call fully cryptographic PRNG, designed so that
 *     obtaining a single value outperforms generating a whole v2 block at
 *     comparable cryptographic strength.
 *
 * Role in the cldiffrt architecture:
 *   - This header is the public, stable API of the library: backend
 *     selection (cldiffrt_set_backend / cldiffrt_get_backend /
 *     cldiffrt_backend_name) plus the full PRNG surface of the original
 *     cldiff.h (v1, v2, v3 for uint8_t .. uint64_t) re-routed through the
 *     runtime dispatcher.
 *   - Every generator call funnels through an internal vtable
 *     (src/cldiffrt_internal.h) that points into one of the backend units
 *     compiled with dedicated ISA flags (src/cldiffrt_scalar.c,
 *     src/cldiffrt_sse2.c, src/cldiffrt_avx2.c, src/cldiffrt_avx512.c).
 *   - Until the OS/host explicitly selects a faster backend, the safe
 *     CLDIFFRT_BACKEND_SCALAR backend is active, so a cold start can never
 *     raise SIGILL.
 *
 * Mathematical guarantees:
 *   - Formulas, rounds, constants and reference test vectors are byte-for-
 *     byte identical to the original Constantless Difference cldiff/cldhash
 *     sources, and every backend produces the exact same output stream
 *     (verified by tests/cldiff_backend_equiv_test).
 *   - cldiffv2 uses one fixed 16-lane block geometry with the unconditional
 *     per-block feed-forward word in every backend: the lane count and the
 *     feed-forward are part of the algorithm, so scalar, SSE2, AVX2 and
 *     AVX-512 are bit-identical to each other and to the single-header
 *     reference, and cldhashrt digests match everywhere.
 *   - All multiplies go through a width-safe wrapping helper (uint64_t
 *     widening, low bits kept), so no signed-overflow UB exists at any
 *     width, and the block output argument is tested without ever forming
 *     &out[0] on a potentially null pointer.
 *
 * Compilation requirements:
 *   - Library units: plain C11 (or C++17/C++20 for the .inc bodies), and
 *     they must compile with -ffreestanding -nostdinc (the check in
 *     tests/freestanding_check.sh supplies the three freestanding C
 *     headers through tests/freestanding_prelude.h only).
 *   - No global -march=native: each backend translation unit is compiled
 *     with its own instruction flags (see CMakeLists.txt).
 *
 * Language support:
 *   - C++: strongly-typed templates (hosted mode only) with compile-time
 *     512-element array verification for cldiffv2.
 *   - C11: type-generic dispatch via `_Generic` and `_Static_assert`.
 *   - C99: explicit type-suffixed functions cldiff[8|16|32|64] etc.
 *   - extern "C" linkage for all C entry points when compiled as C++.
 *
 * Configuration macros (define before including this file):
 *   - CLDIFFRT_H_NORESTRICT    : Disable pointer anti-aliasing (restrict).
 *   - CLDIFFRT_H_NOFORCEINLINE : Disable forced function inlining.
 *
 * Backend selection (OS / application side):
 *   int cldiffrt_set_backend(cldiffrt_backend_t backend);
 *       Returns 0 when the backend is part of this build, < 0 otherwise.
 *       Never executes backend code by itself - the caller is responsible
 *       for knowing that the CPU supports the requested instruction set.
 *   cldiffrt_backend_t cldiffrt_get_backend(void);
 *   const char* cldiffrt_backend_name(cldiffrt_backend_t backend);
 *
 * Quick Start (C++ / C11):
 *   #include "cldiffrt.h"
 *   #include <stdio.h>
 *
 *   int main(void) {
 *       uint64_t p = 0xdead, g = 0xcafe, w = 0xbeef, x = 0x1337;
 *       uint64_t block[CLDIFFRT_V2_BLOCK_SIZE];
 *
 *       if (cldiffrt_set_backend(CLDIFFRT_BACKEND_AVX2) == 0)
 *           printf("AVX2 active\n");
 *
 *       uint64_t r1 = cldiff_fast(&p, &g);
 *       cldiffv2_fast(&p, &g, &w, &x, block);
 *       uint64_t r3 = cldiffv3_fast(&p, &g, &w, &x);
 *
 *       printf("%llu %llu %llu\n",
 *              (unsigned long long)r1,
 *              (unsigned long long)block[0],
 *              (unsigned long long)r3);
 *       return 0;
 *   }
 *
 * License (MIT):
 *   Permission is hereby granted, free of charge, to any person obtaining a copy
 *   of this software and associated documentation files (the "Software"), to deal
 *   in the Software without restriction, including without limitation the rights
 *   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *   copies of the Software, and to permit persons to whom the Software is
 *   furnished to do so, subject to the following conditions:
 *
 *   The above copyright notice and this permission notice shall be included in all
 *   copies or substantial portions of the Software.
 *
 *   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 *   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 *   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 *   SOFTWARE.
 */

#ifndef CLDIFFRT_H
#define CLDIFFRT_H

/*
 * Freestanding-friendly includes. <stdint.h> and <stddef.h> (and
 * <stdbool.h> in cldhashrt.h) are the C headers a freestanding
 * implementation is required to provide, and every C++17/20 implementation
 * ships them as well, so a single set of C includes serves both languages -
 * in hosted builds and in -ffreestanding -nostdinc builds alike. Nothing is
 * shadowed here: the repository root contains no header that could hide the
 * OS's own <stdint.h>/<stddef.h> when the library is consumed with -I.
 */
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
/*
 * The strongly-typed C++ template layer needs <type_traits>. In a true
 * freestanding C++ build (__STDC_HOSTED__ == 0) that header may not exist,
 * so only the extern "C" core is exposed there.
 */
#if !defined(__STDC_HOSTED__) || __STDC_HOSTED__
#include <type_traits>
#define CLDIFFRT_H_CXX_TEMPLATES 1
#endif
#endif

#ifdef CLDIFFRT_H_NORESTRICT
#define CLDIFFRT_H_RESTRICT
#elif defined(_MSC_VER)
#define CLDIFFRT_H_RESTRICT __restrict
#elif defined(__GNUC__) || defined(__clang__)
#define CLDIFFRT_H_RESTRICT __restrict__
#else
#define CLDIFFRT_H_RESTRICT
#endif

#ifdef CLDIFFRT_H_NOFORCEINLINE
#define CLDIFFRT_H_FORCEINLINE inline
#elif defined(_MSC_VER)
#define CLDIFFRT_H_FORCEINLINE __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define CLDIFFRT_H_FORCEINLINE __attribute__((always_inline)) inline
#else
#define CLDIFFRT_H_FORCEINLINE inline
#endif

#if defined(__cplusplus) && __cplusplus >= 201402L
#define CLDIFFRT_H_CONSTEXPR constexpr
#else
#define CLDIFFRT_H_CONSTEXPR
#endif

#if defined(__GNUC__) || defined(__clang__)
#define CLDIFFRT_H_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define CLDIFFRT_H_UNLIKELY(x) (x)
#endif

/* Fixed v2 block size - identical to the original CLDIFF_H_V2_BLOCK_SIZE. */
#define CLDIFFRT_V2_BLOCK_SIZE 512

/* Algorithmic lane count of cldiffv2: fixed at 16 in every backend and
 * every compile-time configuration. The lane count is part of the math -
 * the block state fold sums exactly this many lane states - so it is API,
 * not a tuning knob. */
#define CLDIFFRT_V2_LANES 16

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------- */
/* Runtime backend dispatch (0 lines of assembly, no CPUID in the library).  */
/* ------------------------------------------------------------------------- */

typedef enum cldiffrt_backend {
    /* Portable scalar reference - active until the OS/host says otherwise. */
    CLDIFFRT_BACKEND_SCALAR = 0,
    CLDIFFRT_BACKEND_SSE2   = 1,
    CLDIFFRT_BACKEND_AVX2   = 2,
    CLDIFFRT_BACKEND_AVX512 = 3
} cldiffrt_backend_t;

/*
 * Select the active SIMD backend.
 * Returns 0 on success, < 0 if the backend was not compiled into this
 * build (or the value is out of range). The library never checks the
 * CPU itself: the OS/application must only ask for instruction sets the
 * machine actually supports. Safe on any CPU: the default backend is
 * CLDIFFRT_BACKEND_SCALAR.
 */
int cldiffrt_set_backend(cldiffrt_backend_t backend);

/* Currently active backend (never fails - defaults to SCALAR). */
cldiffrt_backend_t cldiffrt_get_backend(void);

/* Human-readable backend name: "scalar", "sse2", "avx2", "avx512". */
const char* cldiffrt_backend_name(cldiffrt_backend_t backend);

/* Non-zero when the given backend is part of this build. */
int cldiffrt_backend_available(cldiffrt_backend_t backend);

/* ------------------------------------------------------------------------- */
/* PRNG entry points - identical names and semantics to the single-header   */
/* Constantless Difference cldiff.h, routed through the runtime dispatcher   */
/* (see src/cldiffrt_dispatch.c).                                           */
/* ------------------------------------------------------------------------- */

/* v1 - 2-word lightweight scalar generator (safe wrappers). */
uint8_t  cldiff8 (uint8_t*  pp, uint8_t*  gp);
uint16_t cldiff16(uint16_t* pp, uint16_t* gp);
uint32_t cldiff32(uint32_t* pp, uint32_t* gp);
uint64_t cldiff64(uint64_t* pp, uint64_t* gp);

/* v1 - hot-loop kernels (no NULL checks). */
uint8_t  cldiff_fast8 (uint8_t*  pp, uint8_t*  gp);
uint16_t cldiff_fast16(uint16_t* pp, uint16_t* gp);
uint32_t cldiff_fast32(uint32_t* pp, uint32_t* gp);
uint64_t cldiff_fast64(uint64_t* pp, uint64_t* gp);

/* v2 - 512-element, 16-lane SIMD block generator (safe wrappers). */
void cldiffv2_8 (uint8_t*  pp, uint8_t*  gp, uint8_t*  wp, uint8_t*  xp,
                 uint8_t*  out_ptr);
void cldiffv2_16(uint16_t* pp, uint16_t* gp, uint16_t* wp, uint16_t* xp,
                 uint16_t* out_ptr);
void cldiffv2_32(uint32_t* pp, uint32_t* gp, uint32_t* wp, uint32_t* xp,
                 uint32_t* out_ptr);
void cldiffv2_64(uint64_t* pp, uint64_t* gp, uint64_t* wp, uint64_t* xp,
                 uint64_t* out_ptr);

/* v2 - hot-loop kernels (no NULL checks). */
void cldiffv2_fast8 (uint8_t*  pp, uint8_t*  gp, uint8_t*  wp, uint8_t*  xp,
                     uint8_t*  out_ptr);
void cldiffv2_fast16(uint16_t* pp, uint16_t* gp, uint16_t* wp, uint16_t* xp,
                     uint16_t* out_ptr);
void cldiffv2_fast32(uint32_t* pp, uint32_t* gp, uint32_t* wp, uint32_t* xp,
                     uint32_t* out_ptr);
void cldiffv2_fast64(uint64_t* pp, uint64_t* gp, uint64_t* wp, uint64_t* xp,
                     uint64_t* out_ptr);

/* v3 - 5-round deep-mixing scalar generator (safe wrappers). */
uint8_t  cldiffv3_8 (uint8_t*  pp, uint8_t*  gp, uint8_t*  wp, uint8_t*  xp);
uint16_t cldiffv3_16(uint16_t* pp, uint16_t* gp, uint16_t* wp, uint16_t* xp);
uint32_t cldiffv3_32(uint32_t* pp, uint32_t* gp, uint32_t* wp, uint32_t* xp);
uint64_t cldiffv3_64(uint64_t* pp, uint64_t* gp, uint64_t* wp, uint64_t* xp);

/* v3 - hot-loop kernels (no NULL checks). */
uint8_t  cldiffv3_fast8 (uint8_t*  pp, uint8_t*  gp, uint8_t*  wp, uint8_t*  xp);
uint16_t cldiffv3_fast16(uint16_t* pp, uint16_t* gp, uint16_t* wp, uint16_t* xp);
uint32_t cldiffv3_fast32(uint32_t* pp, uint32_t* gp, uint32_t* wp, uint32_t* xp);
uint64_t cldiffv3_fast64(uint64_t* pp, uint64_t* gp, uint64_t* wp, uint64_t* xp);

#ifdef __cplusplus
} /* extern "C" */

#ifdef CLDIFFRT_H_CXX_TEMPLATES

/* ---- C++ strongly-typed wrappers (byte-exact, dispatcher-backed) -------- */

namespace cldiffrt_detail {

    inline void call_v2(uint8_t* p, uint8_t* g, uint8_t* w, uint8_t* x,
                        uint8_t* out) noexcept {
        cldiffv2_fast8(p, g, w, x, out);
    }
    inline void call_v2(uint16_t* p, uint16_t* g, uint16_t* w, uint16_t* x,
                        uint16_t* out) noexcept {
        cldiffv2_fast16(p, g, w, x, out);
    }
    inline void call_v2(uint32_t* p, uint32_t* g, uint32_t* w, uint32_t* x,
                        uint32_t* out) noexcept {
        cldiffv2_fast32(p, g, w, x, out);
    }
    inline void call_v2(uint64_t* p, uint64_t* g, uint64_t* w, uint64_t* x,
                        uint64_t* out) noexcept {
        cldiffv2_fast64(p, g, w, x, out);
    }

    /* Null test for the block output argument that never forms &out[0] on
     * a possibly-null pointer: arrays are never null, pointers are compared
     * directly. */
    template <typename T>
    CLDIFFRT_H_CONSTEXPR CLDIFFRT_H_FORCEINLINE bool v2_out_is_null_impl(
        T* p, std::true_type) noexcept {
        return p == nullptr;
    }

    template <typename T, size_t N>
    CLDIFFRT_H_CONSTEXPR CLDIFFRT_H_FORCEINLINE bool v2_out_is_null_impl(
        T (&)[N], std::false_type) noexcept {
        return false;
    }

    template <typename T>
    CLDIFFRT_H_CONSTEXPR CLDIFFRT_H_FORCEINLINE bool v2_out_is_null(T&& out) noexcept {
        using RawT = typename std::remove_reference<T>::type;
        return v2_out_is_null_impl(out, typename std::is_pointer<RawT>::type());
    }

    template <typename Ty> struct v1_dispatch;
    template <> struct v1_dispatch<uint8_t> {
        static uint8_t call(uint8_t* p, uint8_t* g) noexcept { return cldiff_fast8(p, g); }
    };
    template <> struct v1_dispatch<uint16_t> {
        static uint16_t call(uint16_t* p, uint16_t* g) noexcept { return cldiff_fast16(p, g); }
    };
    template <> struct v1_dispatch<uint32_t> {
        static uint32_t call(uint32_t* p, uint32_t* g) noexcept { return cldiff_fast32(p, g); }
    };
    template <> struct v1_dispatch<uint64_t> {
        static uint64_t call(uint64_t* p, uint64_t* g) noexcept { return cldiff_fast64(p, g); }
    };

    template <typename Ty> struct v3_dispatch;
    template <> struct v3_dispatch<uint8_t> {
        static uint8_t call(uint8_t* p, uint8_t* g, uint8_t* w, uint8_t* x) noexcept {
            return cldiffv3_fast8(p, g, w, x);
        }
    };
    template <> struct v3_dispatch<uint16_t> {
        static uint16_t call(uint16_t* p, uint16_t* g, uint16_t* w, uint16_t* x) noexcept {
            return cldiffv3_fast16(p, g, w, x);
        }
    };
    template <> struct v3_dispatch<uint32_t> {
        static uint32_t call(uint32_t* p, uint32_t* g, uint32_t* w, uint32_t* x) noexcept {
            return cldiffv3_fast32(p, g, w, x);
        }
    };
    template <> struct v3_dispatch<uint64_t> {
        static uint64_t call(uint64_t* p, uint64_t* g, uint64_t* w, uint64_t* x) noexcept {
            return cldiffv3_fast64(p, g, w, x);
        }
    };
} /* namespace cldiffrt_detail */

template <
    typename Ty,
    typename std::enable_if<std::is_integral<Ty>::value && std::is_unsigned<Ty>::value, int>::type = 0
>
CLDIFFRT_H_CONSTEXPR CLDIFFRT_H_FORCEINLINE Ty cldiff_fast(Ty* CLDIFFRT_H_RESTRICT pp,
                                                           Ty* CLDIFFRT_H_RESTRICT gp) noexcept {
    return cldiffrt_detail::v1_dispatch<Ty>::call(pp, gp);
}

template <
    typename Ty,
    typename OutT,
    size_t Lanes = CLDIFFRT_V2_LANES,
    typename std::enable_if<std::is_integral<Ty>::value && std::is_unsigned<Ty>::value, int>::type = 0
>
CLDIFFRT_H_CONSTEXPR CLDIFFRT_H_FORCEINLINE void cldiffv2_fast(
    Ty* CLDIFFRT_H_RESTRICT pp,
    Ty* CLDIFFRT_H_RESTRICT gp,
    Ty* CLDIFFRT_H_RESTRICT wp,
    Ty* CLDIFFRT_H_RESTRICT xp,
    OutT&& out
) noexcept {
    using RawOutT = typename std::remove_reference<OutT>::type;
    static_assert(
        std::is_array<RawOutT>::value || std::is_pointer<RawOutT>::value,
        "cldiffv2: output argument must be a 512-element array or pointer."
        );
    static_assert(
        !std::is_array<RawOutT>::value || (std::extent<RawOutT>::value == CLDIFFRT_V2_BLOCK_SIZE),
        "cldiffv2: output array must have exactly 512 elements."
        );
    static_assert(
        !std::is_array<RawOutT>::value || (sizeof(RawOutT) == CLDIFFRT_V2_BLOCK_SIZE * sizeof(Ty)),
        "cldiffv2: output array byte size must be 512 * sizeof(Ty)."
        );
    /* The 16-lane geometry is part of the algorithm, not a tuning knob. */
    static_assert(
        Lanes == CLDIFFRT_V2_LANES,
        "cldiffv2: Lanes must be CLDIFFRT_V2_LANES (16) - the lane count is part of the algorithm."
        );

    cldiffrt_detail::call_v2(pp, gp, wp, xp, &out[0]);
}

template <
    typename Ty,
    typename std::enable_if<std::is_integral<Ty>::value && std::is_unsigned<Ty>::value, int>::type = 0
>
CLDIFFRT_H_CONSTEXPR CLDIFFRT_H_FORCEINLINE Ty cldiffv3_fast(
    Ty* CLDIFFRT_H_RESTRICT pp,
    Ty* CLDIFFRT_H_RESTRICT gp,
    Ty* CLDIFFRT_H_RESTRICT wp,
    Ty* CLDIFFRT_H_RESTRICT xp
) noexcept {
    return cldiffrt_detail::v3_dispatch<Ty>::call(pp, gp, wp, xp);
}

template <
    typename Ty,
    typename std::enable_if<std::is_integral<Ty>::value && std::is_unsigned<Ty>::value, int>::type = 0
>
CLDIFFRT_H_CONSTEXPR CLDIFFRT_H_FORCEINLINE Ty cldiff(Ty* CLDIFFRT_H_RESTRICT pp,
                                                      Ty* CLDIFFRT_H_RESTRICT gp) noexcept {
    if (CLDIFFRT_H_UNLIKELY((!pp) | (!gp))) return 0;
    return cldiff_fast(pp, gp);
}

template <
    typename Ty,
    typename OutT,
    size_t Lanes = CLDIFFRT_V2_LANES,
    typename std::enable_if<std::is_integral<Ty>::value && std::is_unsigned<Ty>::value, int>::type = 0
>
CLDIFFRT_H_CONSTEXPR CLDIFFRT_H_FORCEINLINE void cldiffv2(
    Ty* CLDIFFRT_H_RESTRICT pp,
    Ty* CLDIFFRT_H_RESTRICT gp,
    Ty* CLDIFFRT_H_RESTRICT wp,
    Ty* CLDIFFRT_H_RESTRICT xp,
    OutT&& out
) noexcept {
    if (!pp || !gp || !wp || !xp || cldiffrt_detail::v2_out_is_null(out)) return;
    cldiffv2_fast<Ty, OutT, Lanes>(pp, gp, wp, xp, static_cast<OutT&&>(out));
}

template <
    typename Ty,
    typename std::enable_if<std::is_integral<Ty>::value && std::is_unsigned<Ty>::value, int>::type = 0
>
CLDIFFRT_H_CONSTEXPR CLDIFFRT_H_FORCEINLINE Ty cldiffv3(
    Ty* CLDIFFRT_H_RESTRICT pp,
    Ty* CLDIFFRT_H_RESTRICT gp,
    Ty* CLDIFFRT_H_RESTRICT wp,
    Ty* CLDIFFRT_H_RESTRICT xp
) noexcept {
    if (CLDIFFRT_H_UNLIKELY((!pp) | (!gp) | (!wp) | (!xp))) return 0;
    return cldiffv3_fast(pp, gp, wp, xp);
}

#endif /* CLDIFFRT_H_CXX_TEMPLATES */
#endif /* __cplusplus */

/* ------------------------------------------------------------------------- */
/* C11 _Generic aliases - the same surface as the single-header cldiff.h.    */
/* ------------------------------------------------------------------------- */
#if !defined(__cplusplus) && defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L

#define cldiff_fast(pp, gp) _Generic((*(pp)), \
        uint8_t:  cldiff_fast8,  \
        uint16_t: cldiff_fast16, \
        uint32_t: cldiff_fast32, \
        uint64_t: cldiff_fast64  \
    )((pp), (gp))

#define cldiff(pp, gp) _Generic((*(pp)), \
        uint8_t:  cldiff8,  \
        uint16_t: cldiff16, \
        uint32_t: cldiff32, \
        uint64_t: cldiff64  \
    )((pp), (gp))

#define cldiffv2_fast(pp, gp, wp, xp, out) do { \
        _Static_assert( \
            sizeof(out) == sizeof(&(out)[0]) || sizeof(out) == CLDIFFRT_V2_BLOCK_SIZE * sizeof((out)[0]), \
            "cldiffv2: output array must have exactly 512 elements." \
        ); \
        _Generic((*(pp)), \
            uint8_t:  cldiffv2_fast8,  \
            uint16_t: cldiffv2_fast16, \
            uint32_t: cldiffv2_fast32, \
            uint64_t: cldiffv2_fast64  \
        )((pp), (gp), (wp), (xp), (out)); \
    } while (0)

#define cldiffv2(pp, gp, wp, xp, out) do { \
        _Static_assert( \
            sizeof(out) == sizeof(&(out)[0]) || sizeof(out) == CLDIFFRT_V2_BLOCK_SIZE * sizeof((out)[0]), \
            "cldiffv2: output array must have exactly 512 elements." \
        ); \
        _Generic((*(pp)), \
            uint8_t:  cldiffv2_8,  \
            uint16_t: cldiffv2_16, \
            uint32_t: cldiffv2_32, \
            uint64_t: cldiffv2_64  \
        )((pp), (gp), (wp), (xp), (out)); \
    } while (0)

#define cldiffv3_fast(pp, gp, wp, xp) _Generic((*(pp)), \
        uint8_t:  cldiffv3_fast8,  \
        uint16_t: cldiffv3_fast16, \
        uint32_t: cldiffv3_fast32, \
        uint64_t: cldiffv3_fast64  \
    )((pp), (gp), (wp), (xp))

#define cldiffv3(pp, gp, wp, xp) _Generic((*(pp)), \
        uint8_t:  cldiffv3_8,  \
        uint16_t: cldiffv3_16, \
        uint32_t: cldiffv3_32, \
        uint64_t: cldiffv3_64  \
    )((pp), (gp), (wp), (xp))

#endif /* C11 _Generic */

#endif /* CLDIFFRT_H */
