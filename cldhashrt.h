/*
 * CLDiffRT - Runtime-Dispatched Constantless Difference Hash Family
 * (cldhash, v3.0)
 * Author: angeloxhek, 2026
 *
 * Description:
 *   cldhashrt is the multi-file, runtime-dispatched descendant of the
 *   original single-header cldhash of the Constantless Difference family
 *   (https://github.com/angeloxhek/cldiff): the same formulas, rounds,
 *   salt derivation, canonical little-endian stream order and 32-byte
 *   digest, bit-for-bit. It routes every heavy block-layer operation (and,
 *   through it, all cldiffv2/cldiffv3 keystream calls) through the
 *   cldiffrt runtime backend dispatcher. The library itself contains ZERO
 *   inline assembly, never includes <cpuid.h>/<intrin.h> and never probes
 *   the CPU.
 *
 * Role in the cldiffrt architecture:
 *   - Public header of the hash family: allocator macros, freestanding
 *     memset/memcpy, the CLDHashBlock, CLDHashResult and CLDHashStream
 *     types for u8/u16/u32/u64, and the header-only hash/stream/string
 *     layers.
 *   - The mathematical block layer (init/gen/crypt/compress/process) is
 *     compiled once per backend into src/cldhashrt_scalar.c,
 *     src/cldhashrt_sse2.c, src/cldhashrt_avx2.c, src/cldhashrt_avx512.c
 *     (body: src/cldhashrt_backend_impl.inc) and exposed through the
 *     dispatcher in src/cldhashrt_dispatch.c. Its cldiffv2 keystream is
 *     the fixed 16-lane generator with the mandatory per-block
 *     feed-forward, so digests never depend on the backend or on any
 *     compile-time configuration.
 *   - Backend selection shares the single cldiffrt switch: whatever the
 *     OS/application selects with cldiffrt_set_backend() (or the
 *     cldhashrt_set_backend() alias) is used by cldiff and cldhash alike.
 *     Until then the safe CLDIFFRT_BACKEND_SCALAR backend is active.
 *
 * Important semantics (read before relying on hash values):
 *   - Hash values are canonical: the keystream always uses the fixed
 *     16-lane cldiffv2 generator, so the same input hashes identically in
 *     every backend and every build. Widths u8/u16/u32 additionally run a
 *     Constantless Difference final avalanche pass, so every output bit
 *     flips with probability ~1/2 for any single flipped input bit at
 *     every width.
 *   - Digest comparison: use the constant-time cldhashrt_digest_equal_ct*
 *     functions (and cldhashrt_bytes_equal_ct for raw buffers) instead of
 *     memcmp whenever the expected digest must not leak through timing.
 *   - Empty input is valid: a non-NULL data pointer with count/length 0
 *     hashes the empty message and returns layers==1 (one-shot APIs) /
 *     a one-layer finalized stream. data == NULL always fails, as does a
 *     NULL output pointer and allocation failure.
 *   - Typed one-shot APIs take TYPE* but access the buffer exclusively
 *     through memcpy-style loads, so any alignment is accepted (no
 *     alignment or strict-aliasing UB). The byte-stream APIs accept
 *     any alignment and any chunking and assemble words in canonical
 *     little-endian order, so a byte stream hashes the same on
 *     little- and big-endian hosts.
 *
 * Allocator (compile-time configuration, no runtime setter):
 *   All internal buffers are allocated through CLDHASHRT_MALLOC_FN /
 *   CLDHASHRT_FREE_FN, each a function designator with signature
 *   void* (*)(size_t) / void (*)(void*):
 *   - Hosted builds (default): plain malloc/free - <stdlib.h> in C,
 *     std::malloc/std::free via <cstdlib> in C++.
 *   - Freestanding builds: no default exists; define both macros before
 *     including this header (and when building the library), or
 *     compilation stops with an #error. Define them consistently for the
 *     whole build: the header layers and the library block layer must
 *     agree on one allocator. There are no allocator globals and nothing
 *     to synchronize between threads/TUs.
 *
 * Mathematical guarantees:
 *   - Formulas, rounds, salt derivation and the 32-byte digest are
 *     byte-for-byte identical to the original Constantless Difference
 *     cldhash; every backend yields the same digests (see
 *     tests/cldhash_test_c11.c, tests/cldhash_test_cpp.cpp and
 *     tests/cldiff_backend_equiv_test.cpp).
 *
 * Requirements:
 *   - C11 (or C++17/C++20 for the template layer), freestanding-safe
 *     (-ffreestanding -nostdinc with the three freestanding C headers and
 *     the allocator macros supplied by tests/freestanding_prelude.h).
 *   - Link against the cldiffrt library units.
 *
 * Language support:
 *   - C11: type-generic `_Generic` macros plus explicit type-suffixed
 *     functions (cldhash_hash_raw8/16/32/64, ...); C99: suffixed only.
 *   - C++17/C++20: templates constrained to unsigned integral types of
 *     1/2/4/8 bytes (a `concept` in C++20, plain templates before) and -
 *     in hosted builds - std::string convenience wrappers (disable with
 *     CLDHASHRT_H_NO_STD_STRING; auto-disabled when freestanding).
 *   - All public types are plain C structs declared inside extern "C" in
 *     C++ mode; all C entry points have extern "C" linkage.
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

#ifndef CLDHASHRT_H
#define CLDHASHRT_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
/*
 * The strongly-typed C++ template layer needs <type_traits>, which is not
 * a freestanding header: it is only pulled in for hosted builds. The
 * extern "C" core (block/stream/string C API) stays available everywhere.
 */
#if !defined(__STDC_HOSTED__) || __STDC_HOSTED__
#include <type_traits>
#define CLDHASHRT_H_HOSTED_CXX 1
#else
#define CLDHASHRT_H_HOSTED_CXX 0
#endif
#if CLDHASHRT_H_HOSTED_CXX && __cplusplus >= 202002L
#include <concepts>
#endif
/*
 * std::string wrappers need a hosted standard library; freestanding C++
 * (e.g. -ffreestanding kernels) keeps only the char* APIs. Define
 * CLDHASHRT_H_NO_STD_STRING to drop them explicitly in hosted builds.
 */
#if CLDHASHRT_H_HOSTED_CXX && !defined(CLDHASHRT_H_NO_STD_STRING)
#include <string>
#define CLDHASHRT_H_HAVE_STD_STRING 1
#else
#define CLDHASHRT_H_HAVE_STD_STRING 0
#endif
#else
#include <stdbool.h>
#endif

#include "cldiffrt.h"

/* ------------------------------------------------------------------------- */
/* Backend selection for the hash family - thin alias over the single        */
/* cldiffrt switch (src/cldhashrt_dispatch.c), so one call drives cldiff    */
/* and cldhash together.                                                    */
/* ------------------------------------------------------------------------- */
#ifdef __cplusplus
extern "C" {
#endif
int cldhashrt_set_backend(cldiffrt_backend_t backend);
cldiffrt_backend_t cldhashrt_get_backend(void);
const char* cldhashrt_backend_name(cldiffrt_backend_t backend);
int cldhashrt_backend_available(cldiffrt_backend_t backend);
#ifdef __cplusplus
} /* extern "C" */
#endif

#define CLDHASHRT_H_BLOCK_SIZE       CLDIFFRT_V2_BLOCK_SIZE
#define CLDHASHRT_H_SALT_SIZE        4U
#define CLDHASHRT_H_HASH_BYTES       32U
#define CLDHASHRT_H_MAX_LAYERS       16U
#define CLDHASHRT_H_BATCH_BLOCKS     1024U
#define CLDHASHRT_H_MAGIC            0x434C4448U /* "CLDH" */
#define CLDHASHRT_H_FULLSTRING_CAP   128U

/* The cldhash keystream uses the cldiffv2 generator with its fixed 16-lane
 * layout (CLDIFFRT_V2_LANES, defined in cldiffrt.h) and the mandatory
 * per-block feed-forward, identical in every backend and configuration. */

#ifdef CLDHASHRT_H_NORESTRICT
#define CLDHASHRT_H_RESTRICT
#elif defined(_MSC_VER)
#define CLDHASHRT_H_RESTRICT __restrict
#elif defined(__GNUC__) || defined(__clang__)
#define CLDHASHRT_H_RESTRICT __restrict__
#else
#define CLDHASHRT_H_RESTRICT
#endif

#if defined(__cplusplus)
#define CLDHASHRT_H_ALIGN_PREFIX(n) alignas(n)
#define CLDHASHRT_H_ALIGN_SUFFIX(n)
#elif defined(_MSC_VER)
#define CLDHASHRT_H_ALIGN_PREFIX(n) __declspec(align(n))
#define CLDHASHRT_H_ALIGN_SUFFIX(n)
#elif defined(__GNUC__) || defined(__clang__)
#define CLDHASHRT_H_ALIGN_PREFIX(n)
#define CLDHASHRT_H_ALIGN_SUFFIX(n) __attribute__((aligned(n)))
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define CLDHASHRT_H_ALIGN_PREFIX(n) _Alignas(n)
#define CLDHASHRT_H_ALIGN_SUFFIX(n)
#else
#define CLDHASHRT_H_ALIGN_PREFIX(n)
#define CLDHASHRT_H_ALIGN_SUFFIX(n)
#endif

#define CLDHASHRT_H_JOIN_I(a, b) a##b
#define CLDHASHRT_H_JOIN(a, b)   CLDHASHRT_H_JOIN_I(a, b)

/* Allocator configuration (compile-time only, no globals, no setters):
 * define BOTH CLDHASHRT_MALLOC_FN and CLDHASHRT_FREE_FN before including
 * this header - and when building the library - to use your own
 * alloc/free (e.g. an arena allocator in a kernel). The referenced
 * functions must be declared before the include. In hosted builds they
 * default to the standard malloc/free; in freestanding builds without
 * user macros this is a hard error, by design. The macros must be
 * defined consistently for the whole build: the header layers
 * (stream/string) and the library block layer allocate through the same
 * designators. */
#if defined(CLDHASHRT_MALLOC_FN) || defined(CLDHASHRT_FREE_FN)
#if !defined(CLDHASHRT_MALLOC_FN) || !defined(CLDHASHRT_FREE_FN)
#error "cldhashrt: define BOTH CLDHASHRT_MALLOC_FN and CLDHASHRT_FREE_FN before including cldhashrt.h"
#endif
#elif defined(__cplusplus)
#if defined(__STDC_HOSTED__) && !__STDC_HOSTED__
#error "cldhashrt: freestanding build: define CLDHASHRT_MALLOC_FN and CLDHASHRT_FREE_FN before including cldhashrt.h"
#else
#include <cstdlib>
#define CLDHASHRT_MALLOC_FN std::malloc
#define CLDHASHRT_FREE_FN std::free
#endif
#elif defined(__STDC_HOSTED__) && !__STDC_HOSTED__
#error "cldhashrt: freestanding build: define CLDHASHRT_MALLOC_FN and CLDHASHRT_FREE_FN before including cldhashrt.h"
#else
#include <stdlib.h>
#define CLDHASHRT_MALLOC_FN malloc
#define CLDHASHRT_FREE_FN free
#endif

static inline void* cldhash_malloc(size_t size)
{
    return CLDHASHRT_MALLOC_FN(size);
}

static inline void cldhash_free(void* ptr)
{
    /* The configured free function must accept NULL, like free(). */
    CLDHASHRT_FREE_FN(ptr);
}

/* Alignment- and aliasing-safe word access: loads/stores go through
 * memcpy semantics (compiler builtin where available, union byte copy
 * otherwise), never through a cast dereference. */
static inline uintptr_t cldhash_load_word(const void* ptr)
{
#if defined(__GNUC__) || defined(__clang__)
    uintptr_t w;
    __builtin_memcpy(&w, ptr, sizeof w);
    return w;
#else
    union { unsigned char b[sizeof(uintptr_t)]; uintptr_t v; } u;
    const unsigned char* bp = (const unsigned char*)ptr;
    size_t j;
    for (j = 0; j < sizeof(uintptr_t); ++j) u.b[j] = bp[j];
    return u.v;
#endif
}

static inline void cldhash_store_word(void* ptr, uintptr_t w)
{
#if defined(__GNUC__) || defined(__clang__)
    __builtin_memcpy(ptr, &w, sizeof w);
#else
    union { unsigned char b[sizeof(uintptr_t)]; uintptr_t v; } u;
    unsigned char* bp = (unsigned char*)ptr;
    size_t j;
    u.v = w;
    for (j = 0; j < sizeof(uintptr_t); ++j) bp[j] = u.b[j];
#endif
}

static inline void* cldhash_memset(
    void* CLDHASHRT_H_RESTRICT ptr,
    int value,
    size_t n)
{
    uint8_t* p8 = (uint8_t*)ptr;
    const uint8_t byte_val = (uint8_t)value;
    uintptr_t pattern = byte_val;
    size_t i = 0;

    pattern |= pattern << 8;
#if UINTPTR_MAX >= 0xFFFFFFFFU
    pattern |= pattern << 16;
#endif
#if UINTPTR_MAX >= 0xFFFFFFFFFFFFFFFFULL
    pattern |= pattern << 32;
#endif

    for (; i + sizeof(uintptr_t) <= n; i += sizeof(uintptr_t))
        cldhash_store_word(p8 + i, pattern);
    for (; i < n; ++i)
        p8[i] = byte_val;
    return ptr;
}

static inline void* cldhash_memcpy(
    void* CLDHASHRT_H_RESTRICT dest,
    const void* CLDHASHRT_H_RESTRICT src,
    size_t n)
{
    uint8_t* d8 = (uint8_t*)dest;
    const uint8_t* s8 = (const uint8_t*)src;
    size_t i = 0;

    for (; i + sizeof(uintptr_t) <= n; i += sizeof(uintptr_t))
        cldhash_store_word(d8 + i, cldhash_load_word(s8 + i));
    for (; i < n; ++i)
        d8[i] = s8[i];
    return dest;
}

/* Constant-time buffer equality: the loop always runs over all n bytes and
 * there is no data-dependent branch or early exit, so the running time does
 * not reveal the position of the first difference. Returns false when
 * either pointer is NULL. */
static inline bool cldhashrt_bytes_equal_ct(const void* a, const void* b, size_t n)
{
    const uint8_t* x = (const uint8_t*)a;
    const uint8_t* y = (const uint8_t*)b;
    uint32_t acc = 0;
    size_t i;

    if (!a || !b)
        return false;

    for (i = 0; i < n; ++i)
        acc |= (uint32_t)(x[i] ^ y[i]);

    /* Branchless zero test: acc | -acc has the top bit set iff acc != 0. */
    acc |= (uint32_t)(0U - acc);
    return (bool)(((acc >> 31) ^ 1U) & 1U);
}

#define CLDHASHRT_H_DECLARE_TYPE(SFX, TYPE)                                   \
    typedef TYPE CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX)                    \
        [CLDHASHRT_H_HASH_BYTES / sizeof(TYPE)];                              \
                                                                            \
    typedef struct CLDHASHRT_H_JOIN(CLDHashBlock, SFX) {                      \
        CLDHASHRT_H_ALIGN_PREFIX(sizeof(uintptr_t))                           \
        TYPE block[CLDHASHRT_H_BLOCK_SIZE]                                    \
        CLDHASHRT_H_ALIGN_SUFFIX(sizeof(uintptr_t));                          \
        TYPE salt[CLDHASHRT_H_SALT_SIZE];                                     \
        size_t realsize;                                                    \
        size_t offset;                                                      \
        TYPE p, g, w, x;                                                    \
    } CLDHASHRT_H_JOIN(CLDHashBlock, SFX);                                    \
                                                                            \
    typedef struct CLDHASHRT_H_JOIN(CLDHashResult, SFX) {                     \
        uint32_t magic;                                                     \
        uint8_t version;                                                    \
        uint8_t bits;                                                       \
        uint16_t layers;                                                    \
        TYPE hash[CLDHASHRT_H_HASH_BYTES / sizeof(TYPE)];                     \
    } CLDHASHRT_H_JOIN(CLDHashResult, SFX);                                   \
                                                                            \
    typedef struct CLDHASHRT_H_JOIN(CLDHashStream, SFX) {                     \
        TYPE* batch_buf;                                                    \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX)* batch_out;                 \
        CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* scratch;                         \
        CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* work_blk;                        \
        size_t batch_count;                                                 \
        size_t layer0_b_idx;                                                \
        TYPE upper_buf[CLDHASHRT_H_MAX_LAYERS][CLDHASHRT_H_BLOCK_SIZE];          \
        size_t upper_count[CLDHASHRT_H_MAX_LAYERS];                           \
        size_t upper_b_idx[CLDHASHRT_H_MAX_LAYERS];                           \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX)                             \
            upper_last[CLDHASHRT_H_MAX_LAYERS];                               \
        uint8_t byte_tail[sizeof(TYPE)];                                   \
        size_t tail_bytes;                                                  \
        bool has_data;                                                      \
        bool finalized;                                                     \
        bool failed;                                                        \
        size_t final_layers;                                                \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) final_hash;                 \
    } CLDHASHRT_H_JOIN(CLDHashStream, SFX)

CLDHASHRT_H_DECLARE_TYPE(8, uint8_t);
CLDHASHRT_H_DECLARE_TYPE(16, uint16_t);
CLDHASHRT_H_DECLARE_TYPE(32, uint32_t);
CLDHASHRT_H_DECLARE_TYPE(64, uint64_t);

#undef CLDHASHRT_H_DECLARE_TYPE

/* -------------------------------------------------------------------------
 * Hash-core helpers - byte-identical formulas from the single-header Constantless Difference cldhash.h:
 *   - cldhash_load*    : memcpy-style typed loads, any alignment;
 *   - cldhash_load_le* : canonical little-endian byte-stream assembly;
 *   - cldhash_postmix* : final avalanche pass for widths < 64 bit;
 *   - cldhash_rotl* / cldhash_vec4_len* : block-layer mixing primitives.
 * Plus the Constantless Difference T-function seed mixer used for the per-block
 * salt. All static inline: internal linkage, no exported symbols.
 * ------------------------------------------------------------------------ */

static inline uint64_t cldhash_rotl64_small(uint64_t x, unsigned s)
{
    return (uint64_t)((x << s) | (x >> (64U - s)));
}

/* Constantless Difference bijective 64-bit seed mixer for (block_index, byte_size,
 * layer): only Klimov-Shamir T steps x + (x*x | 5), xorshifts and
 * rotations by small numbers (<= 64). Every step is a permutation of
 * Z_{2^64}, and (size, layer) enter by XOR with a constant, so distinct
 * block indices (same size/layer) always yield distinct seeds - no
 * short period at any word width, no magic constants. */
static inline uint64_t cldhash_mix_seed64(
    uint64_t block_index, uint64_t byte_size, uint64_t layer)
{
    uint64_t v = block_index;
    v ^= cldhash_rotl64_small(byte_size, 17U);
    v ^= cldhash_rotl64_small(layer, 41U);
    v += (v * v) | 5ULL;
    v ^= v >> 23;
    v = cldhash_rotl64_small(v, 11U);
    v += (v * v) | 5ULL;
    v ^= v >> 29;
    v = cldhash_rotl64_small(v, 5U);
    v += (v * v) | 5ULL;
    return v;
}

/* Wrapping multiply with no signed-overflow UB (upstream CLDHASH_H_MUL). */
#define CLDHASHRT_H_MUL(TYPE, A, B) ((TYPE)((uint64_t)(A) * (uint64_t)(B)))

#define CLDHASHRT_H_DEFINE_HELPERS(SFX, TYPE)                                \
    static inline TYPE CLDHASHRT_H_JOIN(cldhash_load, SFX)(const void* ptr)  \
    {                                                                       \
        union { unsigned char b[sizeof(TYPE)]; TYPE v; } u;                  \
        const unsigned char* bp = (const unsigned char*)ptr;                 \
        size_t j;                                                           \
        for (j = 0; j < sizeof(TYPE); ++j) u.b[j] = bp[j];                   \
        return u.v;                                                         \
    }                                                                       \
                                                                            \
    static inline TYPE CLDHASHRT_H_JOIN(cldhash_load_le, SFX)(               \
        const unsigned char* bp)                                            \
    {                                                                       \
        uint64_t v = 0;                                                     \
        size_t j;                                                           \
        for (j = 0; j < sizeof(TYPE); ++j)                                  \
            v |= (uint64_t)bp[j] << (8U * j);                               \
        return (TYPE)v;                                                     \
    }                                                                       \
                                                                            \
    static inline TYPE CLDHASHRT_H_JOIN(cldhash_postmix, SFX)(TYPE x)        \
    {                                                                       \
        const unsigned W = (unsigned)(sizeof(TYPE) * 8U);                   \
        const unsigned half = W / 2U;                                       \
        const unsigned quarter = W / 4U + 1U;                               \
        x = CLDHASHRT_H_MUL(TYPE, x, (TYPE)((x ^ (TYPE)2U) | (TYPE)1U));     \
        x ^= (TYPE)(x >> half);                                             \
        x = CLDHASHRT_H_MUL(TYPE, x, (TYPE)((x ^ (TYPE)3U) | (TYPE)1U));     \
        x ^= (TYPE)(x >> quarter);                                          \
        x = CLDHASHRT_H_MUL(TYPE, x, (TYPE)((x ^ (TYPE)5U) | (TYPE)1U));     \
        x ^= (TYPE)(x >> half);                                             \
        return x;                                                           \
    }                                                                       \
                                                                            \
    static inline TYPE CLDHASHRT_H_JOIN(cldhash_rotl, SFX)(TYPE value)       \
    {                                                                       \
        const unsigned bits = (unsigned)(sizeof(TYPE) * 8U);                \
        const unsigned shift = bits / 4U + 1U;                              \
        const uint64_t wide = (uint64_t)value;                              \
        return (TYPE)((wide << shift) | (wide >> (bits - shift)));          \
    }                                                                       \
                                                                            \
    static inline TYPE CLDHASHRT_H_JOIN(cldhash_vec4_len, SFX)(              \
        TYPE dx, TYPE dy, TYPE dz, TYPE dw)                                 \
    {                                                                       \
        const unsigned W = (unsigned)(sizeof(TYPE) * 8U);                   \
        const unsigned H = W / 2U;                                          \
        const unsigned S0 = H - 3U;                                         \
        const unsigned S1 = H - 1U;                                         \
        const unsigned S2 = H + 1U;                                         \
        const unsigned S3 = H + 3U;                                         \
        const TYPE c5 = (TYPE)5U;                                           \
                                                                            \
        dx = (TYPE)(dx + (CLDHASHRT_H_MUL(TYPE, dx, dx) | c5));              \
        dy = (TYPE)(dy + (CLDHASHRT_H_MUL(TYPE, dy, dy) | c5));              \
        dz = (TYPE)(dz + (CLDHASHRT_H_MUL(TYPE, dz, dz) | c5));              \
        dw = (TYPE)(dw + (CLDHASHRT_H_MUL(TYPE, dw, dw) | c5));              \
                                                                            \
        TYPE norm = (TYPE)(                                                 \
            (dx ^ (dy >> S0)) +                                             \
            (dy ^ (dz >> S1)) +                                             \
            (dz ^ (dw >> S2)) +                                             \
            (dw ^ (dx >> S3)));                                             \
                                                                            \
        return (TYPE)(norm ^ (norm >> H));                                  \
    }

CLDHASHRT_H_DEFINE_HELPERS(8, uint8_t)
CLDHASHRT_H_DEFINE_HELPERS(16, uint16_t)
CLDHASHRT_H_DEFINE_HELPERS(32, uint32_t)
CLDHASHRT_H_DEFINE_HELPERS(64, uint64_t)

#undef CLDHASHRT_H_DEFINE_HELPERS

/* ------------------------------------------------------------------------- */
/* Block layer - implemented per backend, dispatched at runtime.            */
/* ------------------------------------------------------------------------- */

#ifdef __cplusplus
extern "C" {
#endif
bool cldhash_init_block8(
    CLDHashBlock8* blk,
    size_t n,
    size_t block_index,
    size_t layer,
    size_t pad_bytes);
CLDHashBlock8* cldhash_gen_first_block8(void);
void cldhash_free_block8(CLDHashBlock8* blk);
bool cldhash_gen_next_block8(
    CLDHashBlock8* prev,
    const uint8_t* block,
    size_t n);
bool cldhash_crypt_block8(
    CLDHashBlock8* blk,
    const uint8_t* src,
    size_t n);
bool cldhash_compress_block8(
    const CLDHashBlock8* blk,
    CLDHashBlockResult8 out);
bool cldhash_process_block8(
    CLDHashBlock8* blk,
    const uint8_t* src,
    size_t n,
    CLDHashBlockResult8 out);
#ifdef __cplusplus
} /* extern "C" */
#endif

#ifdef __cplusplus
extern "C" {
#endif
bool cldhash_init_block16(
    CLDHashBlock16* blk,
    size_t n,
    size_t block_index,
    size_t layer,
    size_t pad_bytes);
CLDHashBlock16* cldhash_gen_first_block16(void);
void cldhash_free_block16(CLDHashBlock16* blk);
bool cldhash_gen_next_block16(
    CLDHashBlock16* prev,
    const uint16_t* block,
    size_t n);
bool cldhash_crypt_block16(
    CLDHashBlock16* blk,
    const uint16_t* src,
    size_t n);
bool cldhash_compress_block16(
    const CLDHashBlock16* blk,
    CLDHashBlockResult16 out);
bool cldhash_process_block16(
    CLDHashBlock16* blk,
    const uint16_t* src,
    size_t n,
    CLDHashBlockResult16 out);
#ifdef __cplusplus
} /* extern "C" */
#endif

#ifdef __cplusplus
extern "C" {
#endif
bool cldhash_init_block32(
    CLDHashBlock32* blk,
    size_t n,
    size_t block_index,
    size_t layer,
    size_t pad_bytes);
CLDHashBlock32* cldhash_gen_first_block32(void);
void cldhash_free_block32(CLDHashBlock32* blk);
bool cldhash_gen_next_block32(
    CLDHashBlock32* prev,
    const uint32_t* block,
    size_t n);
bool cldhash_crypt_block32(
    CLDHashBlock32* blk,
    const uint32_t* src,
    size_t n);
bool cldhash_compress_block32(
    const CLDHashBlock32* blk,
    CLDHashBlockResult32 out);
bool cldhash_process_block32(
    CLDHashBlock32* blk,
    const uint32_t* src,
    size_t n,
    CLDHashBlockResult32 out);
#ifdef __cplusplus
} /* extern "C" */
#endif

#ifdef __cplusplus
extern "C" {
#endif
bool cldhash_init_block64(
    CLDHashBlock64* blk,
    size_t n,
    size_t block_index,
    size_t layer,
    size_t pad_bytes);
CLDHashBlock64* cldhash_gen_first_block64(void);
void cldhash_free_block64(CLDHashBlock64* blk);
bool cldhash_gen_next_block64(
    CLDHashBlock64* prev,
    const uint64_t* block,
    size_t n);
bool cldhash_crypt_block64(
    CLDHashBlock64* blk,
    const uint64_t* src,
    size_t n);
bool cldhash_compress_block64(
    const CLDHashBlock64* blk,
    CLDHashBlockResult64 out);
bool cldhash_process_block64(
    CLDHashBlock64* blk,
    const uint64_t* src,
    size_t n,
    CLDHashBlockResult64 out);
#ifdef __cplusplus
} /* extern "C" */
#endif

    static inline size_t cldhash_write_decimal(size_t value, char* out)
{
    char reverse[3U * sizeof(size_t) + 1U];
    size_t digits = 0;

    do {
        reverse[digits++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);

    for (size_t i = 0; i < digits; ++i)
        out[i] = reverse[digits - i - 1U];

    return digits;
}

static inline bool cldhash_make_fullstring(
    uint32_t bits,
    size_t layers,
    const char* hex,
    char* out,
    size_t out_size)
{
    if (!hex || !out || out_size == 0U)
        return false;

    out[0] = '\0';

    char bits_text[3U * sizeof(size_t) + 1U];
    char layers_text[3U * sizeof(size_t) + 1U];

    const size_t bits_len =
        cldhash_write_decimal((size_t)bits, bits_text);
    const size_t layers_len =
        cldhash_write_decimal(layers, layers_text);

    const size_t required =
        6U + bits_len + 1U + layers_len + 1U +
        CLDHASHRT_H_HASH_BYTES * 2U + 1U;

    if (out_size < required)
        return false;

    size_t pos = 0;
    const char prefix[] = "CLDH1/";

    for (size_t i = 0; i < 6U; ++i)
        out[pos++] = prefix[i];

    for (size_t i = 0; i < bits_len; ++i)
        out[pos++] = bits_text[i];

    out[pos++] = '/';

    for (size_t i = 0; i < layers_len; ++i)
        out[pos++] = layers_text[i];

    out[pos++] = '/';

    for (size_t i = 0; i < CLDHASHRT_H_HASH_BYTES * 2U; ++i)
        out[pos++] = hex[i];

    out[pos] = '\0';
    return true;
}

#define CLDHASHRT_H_DEFINE_HASH_API(SFX, TYPE)                               \
    static inline size_t CLDHASHRT_H_JOIN(cldhash_hash_next, SFX)(             \
        const TYPE* data,                                                   \
        size_t size,                                                        \
        size_t layer,                                                       \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) result)                     \
    {                                                                       \
        if (!data || !result)                                              \
            return 0U;                                                      \
                                                                            \
        const size_t OutWords = CLDHASHRT_H_HASH_BYTES / sizeof(TYPE);        \
        CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* local_blk =                      \
            CLDHASHRT_H_JOIN(cldhash_gen_first_block, SFX)();                 \
        if (!local_blk)                                                     \
            return 0U;                                                      \
                                                                            \
        const TYPE* current_data = data;                                    \
        TYPE* previous_data = NULL;                                         \
                                                                            \
        for (;;) {                                                          \
            const size_t block_count =                                     \
                size == 0U ? 1U :                                          \
                size / CLDHASHRT_H_BLOCK_SIZE +                              \
                (size % CLDHASHRT_H_BLOCK_SIZE != 0U);                       \
                                                                            \
            if (block_count > (size_t)-1 / OutWords) {                     \
                cldhash_free(previous_data);                               \
                CLDHASHRT_H_JOIN(cldhash_free_block, SFX)(local_blk);         \
                return 0U;                                                 \
            }                                                               \
                                                                            \
            const size_t next_words = block_count * OutWords;              \
                                                                            \
            if (next_words > (size_t)-1 / sizeof(TYPE)) {                   \
                cldhash_free(previous_data);                               \
                CLDHASHRT_H_JOIN(cldhash_free_block, SFX)(local_blk);         \
                return 0U;                                                 \
            }                                                               \
                                                                            \
            TYPE* next_data = (TYPE*)cldhash_malloc(                       \
                next_words * sizeof(TYPE));                                \
            if (!next_data) {                                               \
                cldhash_free(previous_data);                               \
                CLDHASHRT_H_JOIN(cldhash_free_block, SFX)(local_blk);         \
                return 0U;                                                 \
            }                                                               \
                                                                            \
            bool ok = true;                                                 \
                                                                            \
            for (size_t b = 0; b < block_count; ++b) {                      \
                const size_t word_offset = b * CLDHASHRT_H_BLOCK_SIZE;       \
                const size_t remaining = size - word_offset;               \
                const size_t n = remaining < CLDHASHRT_H_BLOCK_SIZE           \
                    ? remaining : CLDHASHRT_H_BLOCK_SIZE;                    \
                TYPE* slot = next_data + b * OutWords;                     \
                                                                            \
                if (!CLDHASHRT_H_JOIN(cldhash_init_block, SFX)(               \
                        local_blk, n, b, layer, 0U) ||                     \
                    !CLDHASHRT_H_JOIN(cldhash_process_block, SFX)(            \
                        local_blk, current_data + word_offset, n, slot)) {  \
                    ok = false;                                             \
                    break;                                                  \
                }                                                           \
            }                                                               \
                                                                            \
            if (!ok) {                                                      \
                cldhash_free(next_data);                                    \
                cldhash_free(previous_data);                                \
                CLDHASHRT_H_JOIN(cldhash_free_block, SFX)(local_blk);         \
                return 0U;                                                  \
            }                                                               \
                                                                            \
            cldhash_free(previous_data);                                    \
            previous_data = next_data;                                     \
            ++layer;                                                        \
                                                                            \
            if (block_count == 1U) {                                        \
                cldhash_memcpy(                                             \
                    result, previous_data, CLDHASHRT_H_HASH_BYTES);          \
                cldhash_free(previous_data);                                \
                CLDHASHRT_H_JOIN(cldhash_free_block, SFX)(local_blk);         \
                return layer;                                              \
            }                                                               \
                                                                            \
            current_data = previous_data;                                  \
            size = next_words;                                              \
        }                                                                   \
    }                                                                       \
                                                                            \
    static inline size_t CLDHASHRT_H_JOIN(cldhash_hash_raw, SFX)(             \
        const TYPE* data,                                                   \
        size_t count,                                                       \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) result)                     \
    {                                                                       \
        if (!data || !result)                                              \
            return 0U;                                                      \
        return CLDHASHRT_H_JOIN(cldhash_hash_next, SFX)(data, count, 0U, result); \
    }                                                                       \
                                                                            \
    static inline bool CLDHASHRT_H_JOIN(cldhash_hash_struct, SFX)(             \
        const TYPE* data,                                                   \
        size_t count,                                                       \
        CLDHASHRT_H_JOIN(CLDHashResult, SFX)* result)                         \
    {                                                                       \
        if (!data || !result)                                              \
            return false;                                                   \
                                                                            \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) hash = { 0 };               \
        const size_t layers = CLDHASHRT_H_JOIN(cldhash_hash_next, SFX)(       \
            data, count, 0U, hash);                                         \
        if (layers == 0U)                                                   \
            return false;                                                   \
                                                                            \
        result->magic = CLDHASHRT_H_MAGIC;                                    \
        result->version = 1U;                                               \
        result->bits = (uint8_t)(sizeof(TYPE) * 8U);                        \
        result->layers = (uint16_t)(layers & 0xFFFFU);                      \
        cldhash_memcpy(result->hash, hash, CLDHASHRT_H_HASH_BYTES);           \
        return true;                                                        \
    }

CLDHASHRT_H_DEFINE_HASH_API(8, uint8_t)
CLDHASHRT_H_DEFINE_HASH_API(16, uint16_t)
CLDHASHRT_H_DEFINE_HASH_API(32, uint32_t)
CLDHASHRT_H_DEFINE_HASH_API(64, uint64_t)

#undef CLDHASHRT_H_DEFINE_HASH_API

#define CLDHASHRT_H_DEFINE_STRING_API(SFX, TYPE)                             \
    static inline void CLDHASHRT_H_JOIN(cldhash_encode_hex, SFX)(             \
        const TYPE* hash, char out[CLDHASHRT_H_HASH_BYTES * 2U])              \
    {                                                                       \
        static const char hex_chars[] = "0123456789abcdef";                 \
        const size_t words = CLDHASHRT_H_HASH_BYTES / sizeof(TYPE);           \
        const size_t chars_per_word = sizeof(TYPE) * 2U;                    \
                                                                            \
        for (size_t i = 0; i < words; ++i) {                                \
        TYPE value = CLDHASHRT_H_JOIN(cldhash_load, SFX)(                \
            (const unsigned char*)(const void*)hash +                   \
            i * sizeof(TYPE));                                       \
            for (size_t j = chars_per_word; j > 0U; --j) {                  \
                out[i * chars_per_word + j - 1U] =                          \
                    hex_chars[value & (TYPE)0x0FU];                         \
                value = (TYPE)(value >> 4U);                                \
            }                                                               \
        }                                                                   \
    }                                                                       \
                                                                            \
    static inline bool CLDHASHRT_H_JOIN(cldhash_hash_string, SFX)(             \
        const TYPE* data, size_t count, char* out, size_t out_size)         \
    {                                                                       \
        if (!out || out_size < CLDHASHRT_H_HASH_BYTES * 2U + 1U)              \
            return false;                                                   \
        out[0] = '\0';                                                      \
        if (!data)                                                          \
            return false;                                                   \
                                                                            \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) hash = { 0 };               \
        if (CLDHASHRT_H_JOIN(cldhash_hash_raw, SFX)(data, count, hash) == 0U) \
            return false;                                                   \
                                                                            \
        CLDHASHRT_H_JOIN(cldhash_encode_hex, SFX)(hash, out);                 \
        out[CLDHASHRT_H_HASH_BYTES * 2U] = '\0';                              \
        return true;                                                        \
    }                                                                       \
                                                                            \
    static inline bool CLDHASHRT_H_JOIN(cldhash_hash_fullstring, SFX)(         \
        const TYPE* data,                                                   \
        size_t count,                                                       \
        char* out,                                                          \
        size_t out_size)                                                    \
    {                                                                       \
        if (!out || out_size == 0U)                                         \
            return false;                                                   \
        out[0] = '\0';                                                      \
        if (!data)                                                          \
            return false;                                                   \
                                                                            \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) hash = { 0 };               \
        const size_t layers = CLDHASHRT_H_JOIN(cldhash_hash_next, SFX)(       \
            data, count, 0U, hash);                                         \
        if (layers == 0U)                                                   \
            return false;                                                   \
                                                                            \
        char hex[CLDHASHRT_H_HASH_BYTES * 2U + 1U];                           \
        CLDHASHRT_H_JOIN(cldhash_encode_hex, SFX)(hash, hex);                 \
        hex[CLDHASHRT_H_HASH_BYTES * 2U] = '\0';                              \
                                                                            \
        return cldhash_make_fullstring(                                     \
            (uint32_t)(sizeof(TYPE) * 8U), layers, hex, out, out_size);     \
    }

    CLDHASHRT_H_DEFINE_STRING_API(8, uint8_t)
    CLDHASHRT_H_DEFINE_STRING_API(16, uint16_t)
    CLDHASHRT_H_DEFINE_STRING_API(32, uint32_t)
    CLDHASHRT_H_DEFINE_STRING_API(64, uint64_t)

#undef CLDHASHRT_H_DEFINE_STRING_API

/* Constant-time digest comparison: two 256-bit digests of the given width.
 * Runs in time independent of the digest contents - use it instead of
 * memcmp whenever the expected value must not leak through timing. */
#define CLDHASHRT_H_DEFINE_EQUAL_API(SFX, TYPE)                              \
    static inline bool CLDHASHRT_H_JOIN(cldhashrt_digest_equal_ct, SFX)(      \
        const TYPE* a, const TYPE* b)                                        \
    {                                                                        \
        return cldhashrt_bytes_equal_ct(a, b, CLDHASHRT_H_HASH_BYTES);        \
    }

CLDHASHRT_H_DEFINE_EQUAL_API(8, uint8_t)
CLDHASHRT_H_DEFINE_EQUAL_API(16, uint16_t)
CLDHASHRT_H_DEFINE_EQUAL_API(32, uint32_t)
CLDHASHRT_H_DEFINE_EQUAL_API(64, uint64_t)

#undef CLDHASHRT_H_DEFINE_EQUAL_API

#define CLDHASHRT_H_DEFINE_STREAM_API(SFX, TYPE)                             \
    static inline CLDHASHRT_H_JOIN(CLDHashStream, SFX)*                      \
    CLDHASHRT_H_JOIN(cldhash_stream_create, SFX)(void)                       \
    {                                                                       \
        CLDHASHRT_H_JOIN(CLDHashStream, SFX)* st =                            \
            (CLDHASHRT_H_JOIN(CLDHashStream, SFX)*)                           \
            cldhash_malloc(sizeof(CLDHASHRT_H_JOIN(CLDHashStream, SFX)));     \
        if (!st)                                                            \
            return NULL;                                                    \
                                                                            \
        cldhash_memset(st, 0, sizeof(*st));                                 \
                                                                            \
        st->batch_buf = (TYPE*)cldhash_malloc(                              \
            (CLDHASHRT_H_BLOCK_SIZE * CLDHASHRT_H_BATCH_BLOCKS) * sizeof(TYPE));\
        st->batch_out = (CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX)*)          \
            cldhash_malloc(                                                 \
                CLDHASHRT_H_BATCH_BLOCKS *                                   \
                sizeof(CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX)));           \
        st->scratch = CLDHASHRT_H_JOIN(cldhash_gen_first_block, SFX)();       \
        st->work_blk = CLDHASHRT_H_JOIN(cldhash_gen_first_block, SFX)();      \
                                                                            \
        if (!st->batch_buf || !st->batch_out ||                             \
            !st->scratch || !st->work_blk) {                               \
            cldhash_free(st->batch_buf);                                    \
            cldhash_free(st->batch_out);                                    \
            CLDHASHRT_H_JOIN(cldhash_free_block, SFX)(st->scratch);           \
            CLDHASHRT_H_JOIN(cldhash_free_block, SFX)(st->work_blk);          \
            cldhash_free(st);                                               \
            return NULL;                                                    \
        }                                                                   \
                                                                            \
        return st;                                                          \
    }                                                                       \
                                                                            \
    static inline void CLDHASHRT_H_JOIN(cldhash_stream_free, SFX)(            \
        CLDHASHRT_H_JOIN(CLDHashStream, SFX)* st)                             \
    {                                                                       \
        if (!st)                                                            \
            return;                                                         \
        cldhash_free(st->batch_buf);                                        \
        cldhash_free(st->batch_out);                                        \
        CLDHASHRT_H_JOIN(cldhash_free_block, SFX)(st->scratch);               \
        CLDHASHRT_H_JOIN(cldhash_free_block, SFX)(st->work_blk);              \
        cldhash_free(st);                                                   \
    }                                                                       \
                                                                            \
    static inline bool CLDHASHRT_H_JOIN(cldhash_stream_push_upper, SFX)(      \
        CLDHASHRT_H_JOIN(CLDHashStream, SFX)* st,                             \
        size_t layer,                                                       \
        const TYPE* words,                                                  \
        CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* scratch)                         \
    {                                                                       \
        if (!st || !words || !scratch)                                      \
            return false;                                                   \
        if (st->failed || st->finalized ||                                  \
            layer >= CLDHASHRT_H_MAX_LAYERS)                                  \
            return false;                                                   \
                                                                            \
        const size_t OutWords = CLDHASHRT_H_HASH_BYTES / sizeof(TYPE);        \
        if (OutWords > CLDHASHRT_H_BLOCK_SIZE ||                              \
            st->upper_count[layer] % OutWords != 0U ||                      \
            st->upper_count[layer] >                                      \
                CLDHASHRT_H_BLOCK_SIZE - OutWords) {                          \
            st->failed = true;                                              \
            return false;                                                   \
        }                                                                   \
                                                                            \
        if (st->upper_b_idx[layer] == 0U &&                                 \
            st->upper_count[layer] == 0U) {                                 \
            cldhash_memcpy(                                                 \
                st->upper_last[layer], words, CLDHASHRT_H_HASH_BYTES);       \
        }                                                                   \
                                                                            \
        cldhash_memcpy(                                                     \
            &st->upper_buf[layer][st->upper_count[layer]],                  \
            words, CLDHASHRT_H_HASH_BYTES);                                   \
        st->upper_count[layer] += OutWords;                                 \
                                                                            \
        if (st->upper_count[layer] != CLDHASHRT_H_BLOCK_SIZE)                 \
            return true;                                                    \
                                                                            \
        if (layer + 1U >= CLDHASHRT_H_MAX_LAYERS) {                           \
            st->failed = true;                                              \
            return false;                                                   \
        }                                                                   \
                                                                            \
        const size_t n = st->upper_count[layer];                            \
        const size_t block_idx = st->upper_b_idx[layer];                    \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) block_result = { 0 };       \
                                                                            \
        if (!CLDHASHRT_H_JOIN(cldhash_init_block, SFX)(                       \
                scratch, n, block_idx, layer, 0U) ||                        \
            !CLDHASHRT_H_JOIN(cldhash_process_block, SFX)(                    \
                scratch, st->upper_buf[layer], n, block_result)) {          \
            st->failed = true;                                              \
            return false;                                                   \
        }                                                                   \
                                                                            \
        st->upper_b_idx[layer] = block_idx + 1U;                             \
        st->upper_count[layer] = 0U;                                        \
                                                                            \
        if (!CLDHASHRT_H_JOIN(cldhash_stream_push_upper, SFX)(                \
                st, layer + 1U, block_result, scratch)) {                   \
            st->failed = true;                                              \
            return false;                                                   \
        }                                                                   \
                                                                            \
        return true;                                                        \
    }                                                                       \
                                                                            \
    static inline bool CLDHASHRT_H_JOIN(cldhash_stream_flush_batch, SFX)(      \
        CLDHASHRT_H_JOIN(CLDHashStream, SFX)* st,                             \
        size_t last_pad_bytes)                                              \
    {                                                                       \
        if (!st || st->failed || st->finalized)                             \
            return false;                                                   \
        if (st->batch_count == 0U)                                          \
            return true;                                                    \
                                                                            \
        const size_t BatchWords =                                           \
            CLDHASHRT_H_BLOCK_SIZE * CLDHASHRT_H_BATCH_BLOCKS;                  \
        if (st->batch_count > BatchWords || !st->batch_buf ||               \
            !st->batch_out || !st->work_blk || !st->scratch) {              \
            st->failed = true;                                              \
            return false;                                                   \
        }                                                                   \
                                                                            \
        const size_t num_blocks =                                           \
            st->batch_count / CLDHASHRT_H_BLOCK_SIZE +                       \
            (st->batch_count % CLDHASHRT_H_BLOCK_SIZE != 0U);                 \
                                                                            \
        for (size_t b = 0; b < num_blocks; ++b) {                           \
            const size_t word_offset = b * CLDHASHRT_H_BLOCK_SIZE;            \
            const size_t remaining = st->batch_count - word_offset;        \
            const size_t n = remaining < CLDHASHRT_H_BLOCK_SIZE               \
                ? remaining : CLDHASHRT_H_BLOCK_SIZE;                         \
            const size_t pad = b + 1U == num_blocks ? last_pad_bytes : 0U;  \
                                                                            \
            if (!CLDHASHRT_H_JOIN(cldhash_init_block, SFX)(                   \
                    st->work_blk, n, st->layer0_b_idx + b, 0U, pad) ||      \
                !CLDHASHRT_H_JOIN(cldhash_process_block, SFX)(                \
                    st->work_blk, st->batch_buf + word_offset,              \
                    n, st->batch_out[b])) {                                 \
                st->failed = true;                                          \
                return false;                                               \
            }                                                               \
        }                                                                   \
                                                                            \
        for (size_t b = 0; b < num_blocks; ++b) {                           \
            if (!CLDHASHRT_H_JOIN(cldhash_stream_push_upper, SFX)(            \
                    st, 1U, st->batch_out[b], st->scratch)) {               \
                st->failed = true;                                          \
                return false;                                               \
            }                                                               \
        }                                                                   \
                                                                            \
        st->layer0_b_idx += num_blocks;                                     \
        st->batch_count = 0U;                                               \
        return true;                                                        \
    }                                                                       \
                                                                            \
    static inline bool CLDHASHRT_H_JOIN(cldhash_stream_update_bytes, SFX)(     \
        CLDHASHRT_H_JOIN(CLDHashStream, SFX)* st,                             \
        const void* data,                                                   \
        size_t byte_len)                                                    \
    {                                                                       \
        if (!st || !data ||                                                  \
            st->failed || st->finalized)                                    \
            return false;                                                   \
        if (byte_len == 0U)                                                 \
            return true;                                                    \
                                                                            \
        if (!st->batch_buf || st->tail_bytes >= sizeof(TYPE)) {             \
            st->failed = true;                                              \
            return false;                                                   \
        }                                                                   \
                                                                            \
        const uint8_t* src = (const uint8_t*)data;                          \
        size_t remaining = byte_len;                                        \
        st->has_data = true;                                                \
                                                                            \
        if (st->tail_bytes != 0U) {                                         \
            const size_t needed = sizeof(TYPE) - st->tail_bytes;            \
            const size_t take = remaining < needed ? remaining : needed;    \
            cldhash_memcpy(st->byte_tail + st->tail_bytes, src, take);      \
            st->tail_bytes += take;                                        \
            src += take;                                                    \
            remaining -= take;                                             \
                                                                            \
            if (st->tail_bytes < sizeof(TYPE))                             \
                return true;                                                \
                                                                            \
            if (st->batch_count >=                                          \
                CLDHASHRT_H_BLOCK_SIZE * CLDHASHRT_H_BATCH_BLOCKS) {            \
                st->failed = true;                                          \
                return false;                                               \
            }                                                               \
                                                                            \
            st->batch_buf[st->batch_count] =                                \
                CLDHASHRT_H_JOIN(cldhash_load_le, SFX)(st->byte_tail);   \
            ++st->batch_count;                                              \
            st->tail_bytes = 0U;                                            \
                                                                            \
            if (st->batch_count ==                                          \
                    CLDHASHRT_H_BLOCK_SIZE * CLDHASHRT_H_BATCH_BLOCKS &&        \
                !CLDHASHRT_H_JOIN(cldhash_stream_flush_batch, SFX)(st, 0U)) {  \
                return false;                                               \
            }                                                               \
        }                                                                   \
                                                                            \
        size_t full_words = remaining / sizeof(TYPE);                       \
        const size_t final_bytes = remaining % sizeof(TYPE);                \
                                                                            \
        while (full_words != 0U) {                                          \
            const size_t available =                                        \
                CLDHASHRT_H_BLOCK_SIZE * CLDHASHRT_H_BATCH_BLOCKS -             \
                st->batch_count;                                            \
                                                                            \
            if (available == 0U) {                                          \
                if (!CLDHASHRT_H_JOIN(cldhash_stream_flush_batch, SFX)(        \
                        st, 0U))                                            \
                    return false;                                           \
                continue;                                                   \
            }                                                               \
                                                                            \
            const size_t take_words =                                       \
                full_words < available ? full_words : available;           \
            const size_t take_bytes = take_words * sizeof(TYPE);            \
                                                                            \
            {                                                               \
                size_t wi;                                                  \
                for (wi = 0; wi < take_words; ++wi)                         \
                    st->batch_buf[st->batch_count + wi] =                   \
                        CLDHASHRT_H_JOIN(cldhash_load_le, SFX)(                \
                            src + wi * sizeof(TYPE));                       \
            }                                                               \
            st->batch_count += take_words;                                  \
            src += take_bytes;                                              \
            full_words -= take_words;                                       \
                                                                            \
            if (st->batch_count ==                                          \
                    CLDHASHRT_H_BLOCK_SIZE * CLDHASHRT_H_BATCH_BLOCKS &&        \
                !CLDHASHRT_H_JOIN(cldhash_stream_flush_batch, SFX)(st, 0U)) {  \
                return false;                                               \
            }                                                               \
        }                                                                   \
                                                                            \
        if (final_bytes != 0U) {                                            \
            cldhash_memcpy(st->byte_tail, src, final_bytes);                \
            st->tail_bytes = final_bytes;                                   \
        }                                                                   \
                                                                            \
        return true;                                                        \
    }                                                                       \
                                                                            \
    static inline size_t CLDHASHRT_H_JOIN(cldhash_stream_finalize, SFX)(       \
        CLDHASHRT_H_JOIN(CLDHashStream, SFX)* st,                             \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) result)                     \
    {                                                                       \
        if (!st || !result || st->failed)                                   \
            return 0U;                                                      \
                                                                            \
        if (st->finalized) {                                                \
            if (result != st->final_hash) {                                 \
                cldhash_memcpy(                                             \
                    result, st->final_hash, CLDHASHRT_H_HASH_BYTES);         \
            }                                                               \
            return st->final_layers;                                        \
        }                                                                   \
                                                                            \
                                                                            \
        const size_t OutWords = CLDHASHRT_H_HASH_BYTES / sizeof(TYPE);        \
        size_t pad_bytes = 0U;                                              \
                                                                            \
        if (st->tail_bytes != 0U) {                                         \
            if (st->tail_bytes >= sizeof(TYPE) ||                          \
                st->batch_count >=                                          \
                    CLDHASHRT_H_BLOCK_SIZE * CLDHASHRT_H_BATCH_BLOCKS) {        \
                st->failed = true;                                          \
                return 0U;                                                  \
            }                                                               \
                                                                            \
            pad_bytes = sizeof(TYPE) - st->tail_bytes;                     \
            cldhash_memset(                                                 \
                st->byte_tail + st->tail_bytes, 0, pad_bytes);              \
            st->batch_buf[st->batch_count] =                                \
                CLDHASHRT_H_JOIN(cldhash_load_le, SFX)(st->byte_tail);   \
            ++st->batch_count;                                              \
            st->tail_bytes = 0U;                                            \
        }                                                                   \
                                                                            \
        if (st->batch_count != 0U &&                                        \
            !CLDHASHRT_H_JOIN(cldhash_stream_flush_batch, SFX)(               \
                st, pad_bytes)) {                                           \
            st->failed = true;                                              \
            return 0U;                                                      \
        }                                                                   \
                                                                            \
        if (!st->scratch) {                                                 \
            st->failed = true;                                              \
            return 0U;                                                      \
        }                                                                   \
        if (!st->has_data) {                                                \
            /* Empty message (no nonzero-length update was fed): hash one  \
             * zero-length block. src is never dereferenced for n == 0. */  \
            CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) block_result = { 0 };  \
            const TYPE* dummy_src =                                        \
                (const TYPE*)(const void*)st->byte_tail;                    \
            if (!CLDHASHRT_H_JOIN(cldhash_init_block, SFX)(                  \
                    st->scratch, 0U, 0U, 0U, 0U) ||                         \
                !CLDHASHRT_H_JOIN(cldhash_process_block, SFX)(               \
                    st->scratch, dummy_src, 0U, block_result)) {            \
                st->failed = true;                                          \
                return 0U;                                                  \
            }                                                               \
            cldhash_memcpy(                                                 \
                st->final_hash, block_result, CLDHASHRT_H_HASH_BYTES);       \
            st->final_layers = 1U;                                          \
            st->finalized = true;                                           \
            if (result != st->final_hash) {                                 \
                cldhash_memcpy(                                             \
                    result, st->final_hash, CLDHASHRT_H_HASH_BYTES);         \
            }                                                               \
            return 1U;                                                      \
        }                                                                   \
                                                                            \
        for (size_t layer = 1U; layer < CLDHASHRT_H_MAX_LAYERS; ++layer) {    \
            const size_t n = st->upper_count[layer];                       \
            if (n > CLDHASHRT_H_BLOCK_SIZE || n % OutWords != 0U) {           \
                st->failed = true;                                          \
                return 0U;                                                  \
            }                                                               \
                                                                            \
            if (st->upper_b_idx[layer] == 0U && n == OutWords) {            \
                cldhash_memcpy(                                             \
                    st->final_hash, st->upper_last[layer],                  \
                    CLDHASHRT_H_HASH_BYTES);                                  \
                st->final_layers = layer;                                   \
                st->finalized = true;                                       \
                if (result != st->final_hash) {                             \
                    cldhash_memcpy(                                         \
                        result, st->final_hash, CLDHASHRT_H_HASH_BYTES);      \
                }                                                           \
                return layer;                                               \
            }                                                               \
                                                                            \
            if (n == 0U)                                                    \
                continue;                                                   \
                                                                            \
            CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) block_result = { 0 };   \
            if (!CLDHASHRT_H_JOIN(cldhash_init_block, SFX)(                   \
                    st->scratch, n, st->upper_b_idx[layer], layer, 0U) ||   \
                !CLDHASHRT_H_JOIN(cldhash_process_block, SFX)(                \
                    st->scratch, st->upper_buf[layer], n, block_result)) { \
                st->failed = true;                                          \
                return 0U;                                                  \
            }                                                               \
                                                                            \
            ++st->upper_b_idx[layer];                                       \
            st->upper_count[layer] = 0U;                                    \
                                                                            \
            if (!CLDHASHRT_H_JOIN(cldhash_stream_push_upper, SFX)(            \
                    st, layer + 1U, block_result, st->scratch)) {           \
                st->failed = true;                                          \
                return 0U;                                                  \
            }                                                               \
        }                                                                   \
                                                                            \
        st->failed = true;                                                  \
        return 0U;                                                          \
    }                                                                       \
                                                                            \
    static inline bool CLDHASHRT_H_JOIN(cldhash_stream_fullstring, SFX)(       \
        CLDHASHRT_H_JOIN(CLDHashStream, SFX)* st,                             \
        char* out,                                                          \
        size_t out_size)                                                    \
    {                                                                       \
        if (!out || out_size == 0U)                                         \
            return false;                                                   \
        out[0] = '\0';                                                      \
        if (!st)                                                            \
            return false;                                                   \
                                                                            \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) hash = { 0 };               \
        const size_t layers = CLDHASHRT_H_JOIN(cldhash_stream_finalize, SFX)( \
            st, hash);                                                      \
        if (layers == 0U)                                                   \
            return false;                                                   \
                                                                            \
        char hex[CLDHASHRT_H_HASH_BYTES * 2U + 1U];                           \
        CLDHASHRT_H_JOIN(cldhash_encode_hex, SFX)(hash, hex);                 \
        hex[CLDHASHRT_H_HASH_BYTES * 2U] = '\0';                              \
                                                                            \
        return cldhash_make_fullstring(                                     \
            (uint32_t)(sizeof(TYPE) * 8U), layers, hex, out, out_size);     \
    }

    CLDHASHRT_H_DEFINE_STREAM_API(8, uint8_t)
    CLDHASHRT_H_DEFINE_STREAM_API(16, uint16_t)
    CLDHASHRT_H_DEFINE_STREAM_API(32, uint32_t)
    CLDHASHRT_H_DEFINE_STREAM_API(64, uint64_t)

#undef CLDHASHRT_H_DEFINE_STREAM_API

#ifdef __cplusplus

/*
 * The strongly-typed C++ template layer needs <type_traits> and a hosted
 * standard library (both wired in the include block above); freestanding
 * builds keep only the extern "C" API. C++17 compiles the same templates
 * with plain `typename` parameters; C++20 adds the concept form.
 */
#if CLDHASHRT_H_HOSTED_CXX

    template <typename Ty>
inline constexpr bool cldhash_is_supported_v =
std::is_integral_v<Ty> &&
!std::is_same_v<std::remove_cv_t<Ty>, bool> &&
(sizeof(Ty) == 1U || sizeof(Ty) == 2U ||
    sizeof(Ty) == 4U || sizeof(Ty) == 8U);

#if __cplusplus >= 202002L
template <typename Ty>
concept CLDHashIntType = cldhash_is_supported_v<Ty>;

#define CLDHASHRT_H_TEMPLATE_TY       template <CLDHashIntType Ty>
#define CLDHASHRT_H_TEMPLATE_TY_DEFAULT \
    template <CLDHashIntType Ty = uintptr_t>
#else
/* Pre-C++20: same templates without the (C++20-only) concept syntax. */
#define CLDHASHRT_H_TEMPLATE_TY       template <typename Ty>
#define CLDHASHRT_H_TEMPLATE_TY_DEFAULT \
    template <typename Ty = uintptr_t>
#endif

template <size_t Size>
struct cldhash_uint_by_size;

template <>
struct cldhash_uint_by_size<1> { using type = uint8_t; };

template <>
struct cldhash_uint_by_size<2> { using type = uint16_t; };

template <>
struct cldhash_uint_by_size<4> { using type = uint32_t; };

template <>
struct cldhash_uint_by_size<8> { using type = uint64_t; };

CLDHASHRT_H_TEMPLATE_TY
using cldhash_uint_t = typename cldhash_uint_by_size<sizeof(Ty)>::type;

template <size_t Size>
struct cldhash_types_by_size;

template <>
struct cldhash_types_by_size<1> {
    using block = CLDHashBlock8;
    using result = CLDHashResult8;
    using stream = CLDHashStream8;
};

template <>
struct cldhash_types_by_size<2> {
    using block = CLDHashBlock16;
    using result = CLDHashResult16;
    using stream = CLDHashStream16;
};

template <>
struct cldhash_types_by_size<4> {
    using block = CLDHashBlock32;
    using result = CLDHashResult32;
    using stream = CLDHashStream32;
};

template <>
struct cldhash_types_by_size<8> {
    using block = CLDHashBlock64;
    using result = CLDHashResult64;
    using stream = CLDHashStream64;
};

CLDHASHRT_H_TEMPLATE_TY_DEFAULT
using CLDHashBlockResult =
cldhash_uint_t<Ty>[CLDHASHRT_H_HASH_BYTES / sizeof(cldhash_uint_t<Ty>)];

CLDHASHRT_H_TEMPLATE_TY_DEFAULT
using CLDHashBlock =
typename cldhash_types_by_size<sizeof(cldhash_uint_t<Ty>)>::block;

CLDHASHRT_H_TEMPLATE_TY_DEFAULT
using CLDHashResult =
typename cldhash_types_by_size<sizeof(cldhash_uint_t<Ty>)>::result;

CLDHASHRT_H_TEMPLATE_TY_DEFAULT
using CLDHashStream =
typename cldhash_types_by_size<sizeof(cldhash_uint_t<Ty>)>::stream;

CLDHASHRT_H_TEMPLATE_TY
inline cldhash_uint_t<Ty> cldhash_rotl(cldhash_uint_t<Ty> value) noexcept
{
    using UTy = cldhash_uint_t<Ty>;

    if constexpr (sizeof(UTy) == 1U)
        return cldhash_rotl8(value);
    else if constexpr (sizeof(UTy) == 2U)
        return cldhash_rotl16(value);
    else if constexpr (sizeof(UTy) == 4U)
        return cldhash_rotl32(value);
    else
        return cldhash_rotl64(value);
}

CLDHASHRT_H_TEMPLATE_TY
inline cldhash_uint_t<Ty> cldhash_vec4_len(
    cldhash_uint_t<Ty> dx,
    cldhash_uint_t<Ty> dy,
    cldhash_uint_t<Ty> dz,
    cldhash_uint_t<Ty> dw)
{
    using UTy = cldhash_uint_t<Ty>;

    if constexpr (sizeof(UTy) == 1U)
        return cldhash_vec4_len8(dx, dy, dz, dw);
    else if constexpr (sizeof(UTy) == 2U)
        return cldhash_vec4_len16(dx, dy, dz, dw);
    else if constexpr (sizeof(UTy) == 4U)
        return cldhash_vec4_len32(dx, dy, dz, dw);
    else
        return cldhash_vec4_len64(dx, dy, dz, dw);
}

CLDHASHRT_H_TEMPLATE_TY_DEFAULT
inline CLDHashBlock<Ty>* cldhash_gen_first_block()
{
    if constexpr (sizeof(cldhash_uint_t<Ty>) == 1U)
        return cldhash_gen_first_block8();
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 2U)
        return cldhash_gen_first_block16();
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 4U)
        return cldhash_gen_first_block32();
    else
        return cldhash_gen_first_block64();
}

CLDHASHRT_H_TEMPLATE_TY
inline void cldhash_free_block(CLDHashBlock<Ty>* blk)
{
    if constexpr (sizeof(cldhash_uint_t<Ty>) == 1U)
        cldhash_free_block8(blk);
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 2U)
        cldhash_free_block16(blk);
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 4U)
        cldhash_free_block32(blk);
    else
        cldhash_free_block64(blk);
}

CLDHASHRT_H_TEMPLATE_TY
inline bool cldhash_init_block(
    CLDHashBlock<Ty>* blk,
    size_t n,
    size_t block_index,
    size_t layer,
    size_t pad_bytes = 0U) noexcept
{
    if constexpr (sizeof(cldhash_uint_t<Ty>) == 1U)
        return cldhash_init_block8(blk, n, block_index, layer, pad_bytes);
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 2U)
        return cldhash_init_block16(blk, n, block_index, layer, pad_bytes);
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 4U)
        return cldhash_init_block32(blk, n, block_index, layer, pad_bytes);
    else
        return cldhash_init_block64(blk, n, block_index, layer, pad_bytes);
}

CLDHASHRT_H_TEMPLATE_TY
inline bool cldhash_gen_next_block(
    CLDHashBlock<Ty>* prev,
    const Ty* block,
    size_t n)
{
    using UTy = cldhash_uint_t<Ty>;
    const UTy* src = reinterpret_cast<const UTy*>(block);

    if constexpr (sizeof(UTy) == 1U)
        return cldhash_gen_next_block8(prev, src, n);
    else if constexpr (sizeof(UTy) == 2U)
        return cldhash_gen_next_block16(prev, src, n);
    else if constexpr (sizeof(UTy) == 4U)
        return cldhash_gen_next_block32(prev, src, n);
    else
        return cldhash_gen_next_block64(prev, src, n);
}

CLDHASHRT_H_TEMPLATE_TY
inline bool cldhash_crypt_block(
    CLDHashBlock<Ty>* blk,
    const Ty* src,
    size_t n)
{
    using UTy = cldhash_uint_t<Ty>;
    const UTy* words = reinterpret_cast<const UTy*>(src);

    if constexpr (sizeof(UTy) == 1U)
        return cldhash_crypt_block8(blk, words, n);
    else if constexpr (sizeof(UTy) == 2U)
        return cldhash_crypt_block16(blk, words, n);
    else if constexpr (sizeof(UTy) == 4U)
        return cldhash_crypt_block32(blk, words, n);
    else
        return cldhash_crypt_block64(blk, words, n);
}

CLDHASHRT_H_TEMPLATE_TY
inline bool cldhash_compress_block(
    const CLDHashBlock<Ty>* blk,
    CLDHashBlockResult<Ty> out)
{
    using UTy = cldhash_uint_t<Ty>;

    if constexpr (sizeof(UTy) == 1U)
        return cldhash_compress_block8(blk, out);
    else if constexpr (sizeof(UTy) == 2U)
        return cldhash_compress_block16(blk, out);
    else if constexpr (sizeof(UTy) == 4U)
        return cldhash_compress_block32(blk, out);
    else
        return cldhash_compress_block64(blk, out);
}

CLDHASHRT_H_TEMPLATE_TY_DEFAULT
inline size_t cldhash_hash_next(
    const Ty* data,
    size_t count,
    size_t layer,
    CLDHashBlockResult<Ty> result)
{
    using UTy = cldhash_uint_t<Ty>;
    const UTy* words = reinterpret_cast<const UTy*>(data);

    if constexpr (sizeof(UTy) == 1U)
        return cldhash_hash_next8(words, count, layer, result);
    else if constexpr (sizeof(UTy) == 2U)
        return cldhash_hash_next16(words, count, layer, result);
    else if constexpr (sizeof(UTy) == 4U)
        return cldhash_hash_next32(words, count, layer, result);
    else
        return cldhash_hash_next64(words, count, layer, result);
}

CLDHASHRT_H_TEMPLATE_TY_DEFAULT
inline size_t cldhash_hash_raw(
    const Ty* data,
    size_t count,
    CLDHashBlockResult<Ty> result)
{
    using UTy = cldhash_uint_t<Ty>;
    const UTy* words = reinterpret_cast<const UTy*>(data);

    if constexpr (sizeof(UTy) == 1U)
        return cldhash_hash_raw8(words, count, result);
    else if constexpr (sizeof(UTy) == 2U)
        return cldhash_hash_raw16(words, count, result);
    else if constexpr (sizeof(UTy) == 4U)
        return cldhash_hash_raw32(words, count, result);
    else
        return cldhash_hash_raw64(words, count, result);
}

CLDHASHRT_H_TEMPLATE_TY_DEFAULT
inline bool cldhash_hash_struct(
    const Ty* data,
    size_t count,
    CLDHashResult<Ty>* result)
{
    using UTy = cldhash_uint_t<Ty>;
    const UTy* words = reinterpret_cast<const UTy*>(data);

    if constexpr (sizeof(UTy) == 1U)
        return cldhash_hash_struct8(words, count, result);
    else if constexpr (sizeof(UTy) == 2U)
        return cldhash_hash_struct16(words, count, result);
    else if constexpr (sizeof(UTy) == 4U)
        return cldhash_hash_struct32(words, count, result);
    else
        return cldhash_hash_struct64(words, count, result);
}

CLDHASHRT_H_TEMPLATE_TY_DEFAULT
inline CLDHashStream<Ty>* cldhash_stream_create()
{
    if constexpr (sizeof(cldhash_uint_t<Ty>) == 1U)
        return cldhash_stream_create8();
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 2U)
        return cldhash_stream_create16();
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 4U)
        return cldhash_stream_create32();
    else
        return cldhash_stream_create64();
}

CLDHASHRT_H_TEMPLATE_TY
inline void cldhash_stream_free(CLDHashStream<Ty>* st)
{
    if constexpr (sizeof(cldhash_uint_t<Ty>) == 1U)
        cldhash_stream_free8(st);
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 2U)
        cldhash_stream_free16(st);
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 4U)
        cldhash_stream_free32(st);
    else
        cldhash_stream_free64(st);
}

CLDHASHRT_H_TEMPLATE_TY
inline bool cldhashrt_digest_equal_ct(const Ty* a, const Ty* b) noexcept
{
    using UTy = cldhash_uint_t<Ty>;

    if constexpr (sizeof(UTy) == 1U)
        return cldhashrt_digest_equal_ct8(
            reinterpret_cast<const uint8_t*>(a), reinterpret_cast<const uint8_t*>(b));
    else if constexpr (sizeof(UTy) == 2U)
        return cldhashrt_digest_equal_ct16(
            reinterpret_cast<const uint16_t*>(a), reinterpret_cast<const uint16_t*>(b));
    else if constexpr (sizeof(UTy) == 4U)
        return cldhashrt_digest_equal_ct32(
            reinterpret_cast<const uint32_t*>(a), reinterpret_cast<const uint32_t*>(b));
    else
        return cldhashrt_digest_equal_ct64(
            reinterpret_cast<const uint64_t*>(a), reinterpret_cast<const uint64_t*>(b));
}

CLDHASHRT_H_TEMPLATE_TY
inline bool cldhash_stream_update_bytes(
    CLDHashStream<Ty>* st,
    const void* data,
    size_t byte_len)
{
    if constexpr (sizeof(cldhash_uint_t<Ty>) == 1U)
        return cldhash_stream_update_bytes8(st, data, byte_len);
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 2U)
        return cldhash_stream_update_bytes16(st, data, byte_len);
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 4U)
        return cldhash_stream_update_bytes32(st, data, byte_len);
    else
        return cldhash_stream_update_bytes64(st, data, byte_len);
}

CLDHASHRT_H_TEMPLATE_TY
inline bool cldhash_stream_flush_batch(
    CLDHashStream<Ty>* st,
    size_t last_pad_bytes = 0U)
{
    if constexpr (sizeof(cldhash_uint_t<Ty>) == 1U)
        return cldhash_stream_flush_batch8(st, last_pad_bytes);
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 2U)
        return cldhash_stream_flush_batch16(st, last_pad_bytes);
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 4U)
        return cldhash_stream_flush_batch32(st, last_pad_bytes);
    else
        return cldhash_stream_flush_batch64(st, last_pad_bytes);
}

CLDHASHRT_H_TEMPLATE_TY
inline size_t cldhash_stream_finalize(
    CLDHashStream<Ty>* st,
    CLDHashBlockResult<Ty> result)
{
    using UTy = cldhash_uint_t<Ty>;

    if constexpr (sizeof(UTy) == 1U)
        return cldhash_stream_finalize8(st, result);
    else if constexpr (sizeof(UTy) == 2U)
        return cldhash_stream_finalize16(st, result);
    else if constexpr (sizeof(UTy) == 4U)
        return cldhash_stream_finalize32(st, result);
    else
        return cldhash_stream_finalize64(st, result);
}

#if CLDHASHRT_H_HAVE_STD_STRING /* std::string API needs a hosted stdlib */
CLDHASHRT_H_TEMPLATE_TY_DEFAULT
inline std::string cldhash_hash_string(const Ty* data, size_t count)
{
    using UTy = cldhash_uint_t<Ty>;
    char out[CLDHASHRT_H_HASH_BYTES * 2U + 1U];
    bool ok;

    if constexpr (sizeof(UTy) == 1U)
        ok = cldhash_hash_string8(
            reinterpret_cast<const uint8_t*>(data), count, out, sizeof(out));
    else if constexpr (sizeof(UTy) == 2U)
        ok = cldhash_hash_string16(
            reinterpret_cast<const uint16_t*>(data), count, out, sizeof(out));
    else if constexpr (sizeof(UTy) == 4U)
        ok = cldhash_hash_string32(
            reinterpret_cast<const uint32_t*>(data), count, out, sizeof(out));
    else
        ok = cldhash_hash_string64(
            reinterpret_cast<const uint64_t*>(data), count, out, sizeof(out));

    return ok ? std::string(out) : std::string();
}
#endif /* CLDHASHRT_H_HAVE_STD_STRING */

#if CLDHASHRT_H_HAVE_STD_STRING /* std::string API needs a hosted stdlib */
CLDHASHRT_H_TEMPLATE_TY_DEFAULT
inline std::string cldhash_hash_fullstring(const Ty* data, size_t count)
{
    using UTy = cldhash_uint_t<Ty>;
    char out[CLDHASHRT_H_FULLSTRING_CAP];
    bool ok;

    if constexpr (sizeof(UTy) == 1U)
        ok = cldhash_hash_fullstring8(
            reinterpret_cast<const uint8_t*>(data), count, out, sizeof(out));
    else if constexpr (sizeof(UTy) == 2U)
        ok = cldhash_hash_fullstring16(
            reinterpret_cast<const uint16_t*>(data), count, out, sizeof(out));
    else if constexpr (sizeof(UTy) == 4U)
        ok = cldhash_hash_fullstring32(
            reinterpret_cast<const uint32_t*>(data), count, out, sizeof(out));
    else
        ok = cldhash_hash_fullstring64(
            reinterpret_cast<const uint64_t*>(data), count, out, sizeof(out));

    return ok ? std::string(out) : std::string();
}
#endif /* CLDHASHRT_H_HAVE_STD_STRING */

#if CLDHASHRT_H_HAVE_STD_STRING /* std::string API needs a hosted stdlib */
CLDHASHRT_H_TEMPLATE_TY
inline std::string cldhash_stream_fullstring(CLDHashStream<Ty>* st)
{
    char out[CLDHASHRT_H_FULLSTRING_CAP];
    bool ok;

    if constexpr (sizeof(cldhash_uint_t<Ty>) == 1U)
        ok = cldhash_stream_fullstring8(st, out, sizeof(out));
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 2U)
        ok = cldhash_stream_fullstring16(st, out, sizeof(out));
    else if constexpr (sizeof(cldhash_uint_t<Ty>) == 4U)
        ok = cldhash_stream_fullstring32(st, out, sizeof(out));
    else
        ok = cldhash_stream_fullstring64(st, out, sizeof(out));

    return ok ? std::string(out) : std::string();
}
#endif /* CLDHASHRT_H_HAVE_STD_STRING */

#undef CLDHASHRT_H_TEMPLATE_TY
#undef CLDHASHRT_H_TEMPLATE_TY_DEFAULT

#endif /* hosted C++ template layer */

#endif /* __cplusplus */

#if !defined(__cplusplus) && \
    defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L

#define CLDHASHRT_H_PICK_DATA(EXPR, F8, F16, F32, F64)                       \
    _Generic((EXPR),                                                        \
        uint8_t*: F8, const uint8_t*: F8,                                   \
        uint16_t*: F16, const uint16_t*: F16,                               \
        uint32_t*: F32, const uint32_t*: F32,                               \
        uint64_t*: F64, const uint64_t*: F64)

#define CLDHASHRT_H_PICK_BLOCK(PTR, F8, F16, F32, F64)                       \
    _Generic((PTR),                                                         \
        CLDHashBlock8*: F8, CLDHashBlock16*: F16,                           \
        CLDHashBlock32*: F32, CLDHashBlock64*: F64)

#define CLDHASHRT_H_PICK_CONST_BLOCK(PTR, F8, F16, F32, F64)                 \
    _Generic((PTR),                                                         \
        CLDHashBlock8*: F8, const CLDHashBlock8*: F8,                       \
        CLDHashBlock16*: F16, const CLDHashBlock16*: F16,                   \
        CLDHashBlock32*: F32, const CLDHashBlock32*: F32,                   \
        CLDHashBlock64*: F64, const CLDHashBlock64*: F64)

#define CLDHASHRT_H_PICK_STREAM(PTR, F8, F16, F32, F64)                      \
    _Generic((PTR),                                                         \
        CLDHashStream8*: F8, CLDHashStream16*: F16,                         \
        CLDHashStream32*: F32, CLDHashStream64*: F64)

#define cldhash_init_block(blk, n, idx, layer, pad)                         \
    CLDHASHRT_H_PICK_BLOCK(blk, cldhash_init_block8,                          \
        cldhash_init_block16, cldhash_init_block32,                         \
        cldhash_init_block64)(blk, n, idx, layer, pad)

#define cldhash_crypt_block(blk, src, n)                                    \
    CLDHASHRT_H_PICK_BLOCK(blk, cldhash_crypt_block8,                         \
        cldhash_crypt_block16, cldhash_crypt_block32,                       \
        cldhash_crypt_block64)(blk, src, n)

#define cldhash_compress_block(blk, out)                                    \
    CLDHASHRT_H_PICK_CONST_BLOCK(blk, cldhash_compress_block8,                \
        cldhash_compress_block16, cldhash_compress_block32,                 \
        cldhash_compress_block64)(blk, out)

#define cldhash_hash_next(data, size, layer, out)                           \
    CLDHASHRT_H_PICK_DATA((data) + 0, cldhash_hash_next8,                     \
        cldhash_hash_next16, cldhash_hash_next32,                           \
        cldhash_hash_next64)(data, size, layer, out)

#define cldhash_hash_raw(data, count, out)                                  \
    CLDHASHRT_H_PICK_DATA((data) + 0, cldhash_hash_raw8,                      \
        cldhash_hash_raw16, cldhash_hash_raw32,                             \
        cldhash_hash_raw64)(data, count, out)

#define cldhash_hash_struct(data, count, out)                               \
    CLDHASHRT_H_PICK_DATA((data) + 0, cldhash_hash_struct8,                   \
        cldhash_hash_struct16, cldhash_hash_struct32,                       \
        cldhash_hash_struct64)(data, count, out)

#define cldhash_hash_string(data, count, out, out_size)                     \
    CLDHASHRT_H_PICK_DATA((data) + 0, cldhash_hash_string8,                   \
        cldhash_hash_string16, cldhash_hash_string32,                       \
        cldhash_hash_string64)(data, count, out, out_size)

#define cldhash_hash_fullstring(data, count, out, out_size)                 \
    CLDHASHRT_H_PICK_DATA((data) + 0, cldhash_hash_fullstring8,               \
        cldhash_hash_fullstring16, cldhash_hash_fullstring32,               \
        cldhash_hash_fullstring64)(data, count, out, out_size)

#define cldhashrt_digest_equal_ct(a, b)                                     \
    CLDHASHRT_H_PICK_DATA((a) + 0, cldhashrt_digest_equal_ct8,                \
        cldhashrt_digest_equal_ct16, cldhashrt_digest_equal_ct32,           \
        cldhashrt_digest_equal_ct64)(a, b)

#define cldhash_stream_update_bytes(st, data, len)                          \
    CLDHASHRT_H_PICK_STREAM(st, cldhash_stream_update_bytes8,                 \
        cldhash_stream_update_bytes16, cldhash_stream_update_bytes32,       \
        cldhash_stream_update_bytes64)(st, data, len)

#define cldhash_stream_flush_batch(st, pad)                                 \
    CLDHASHRT_H_PICK_STREAM(st, cldhash_stream_flush_batch8,                  \
        cldhash_stream_flush_batch16, cldhash_stream_flush_batch32,         \
        cldhash_stream_flush_batch64)(st, pad)

#define cldhash_stream_finalize(st, out)                                    \
    CLDHASHRT_H_PICK_STREAM(st, cldhash_stream_finalize8,                     \
        cldhash_stream_finalize16, cldhash_stream_finalize32,               \
        cldhash_stream_finalize64)(st, out)

#define cldhash_stream_free(st)                                             \
    CLDHASHRT_H_PICK_STREAM(st, cldhash_stream_free8,                         \
        cldhash_stream_free16, cldhash_stream_free32,                       \
        cldhash_stream_free64)(st)

#define cldhash_stream_fullstring(st, out, out_size)                        \
    CLDHASHRT_H_PICK_STREAM(st, cldhash_stream_fullstring8,                    \
        cldhash_stream_fullstring16, cldhash_stream_fullstring32,           \
        cldhash_stream_fullstring64)(st, out, out_size)

#define cldhash_stream_create_for(TYPE)                                     \
    _Generic(((TYPE*)0),                                                    \
        uint8_t*: cldhash_stream_create8,                                   \
        uint16_t*: cldhash_stream_create16,                                 \
        uint32_t*: cldhash_stream_create32,                                 \
        uint64_t*: cldhash_stream_create64)()

#endif /* C11 generic API */

#undef CLDHASHRT_H_RESTRICT
#undef CLDHASHRT_H_ALIGN_PREFIX
#undef CLDHASHRT_H_ALIGN_SUFFIX
#undef CLDHASHRT_H_JOIN
#undef CLDHASHRT_H_JOIN_I
#undef CLDHASHRT_H_CALL_DIFFV2
#undef CLDHASHRT_H_CALL_DIFFV3

#undef CLDHASHRT_H_HAVE_STD_STRING
#undef CLDHASHRT_H_HOSTED_CXX

#endif /* CLDHASHRT_H_ */