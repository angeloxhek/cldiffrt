/*
 * CLDiffRT - cldhash block-layer implementation body (per backend).
 *
 * Purpose:
 *   Verbatim port of the mathematical block layer of the original
 *   single-header cldhash.h (init/gen/crypt/compress/process block for
 *   u8/u16/u32/u64) in a form instantiated once per backend translation
 *   unit. THIS FILE IS NOT STANDALONE: the including backend unit must
 *   define
 *       #define CLDHASHRT_BACKEND <scalar|sse2|avx2|avx512>
 *   before the #include.
 *
 * Role in the cldiffrt architecture:
 *   src/cldhashrt_scalar.c, src/cldhashrt_sse2.c, src/cldhashrt_avx2.c
 *   and src/cldhashrt_avx512.c include this body compiled with their own
 *   ISA flags. The exported kernels get backend-prefixed names via
 *   CLDHASHRT_FN and are published through cldhash_backend_vt (see
 *   src/cldhashrt_internal.h). The higher hash/stream/string layers stay
 *   header-only in cldhashrt.h and call back into the dispatcher, so a
 *   single backend switch accelerates cldiff and cldhash together.
 *
 * Mathematical guarantees:
 *   Formulas, rounds, constants, salt derivation and digest format are
 *   byte-for-byte the original cldhash.h code INCLUDING the upstream
 *   P1-P8 changeset (canonical fixed 16-lane clddiffv2 keystream, width
 *   final avalanche, T-function seed salt, canonical little-endian word
 *   loads, honest byte realsize units, tail words retaining keystream)
 *   - only exported symbol names differ, so every backend produces
 *   identical 256-bit digests.
 *
 * Requirements:
 *   - C11 or C++17/20; freestanding-safe (-ffreestanding -nostdinc with
 *     tests/freestanding_prelude.h supplying the C headers).
 *   - No inline assembly, no intrinsics, no CPUID.
 *
 * Compatibility:
 *   - C and C++ (extern "C" linkage inherited from cldhashrt.h).
 */

#ifndef CLDHASHRT_BACKEND_DEFINED
#error "cldhashrt_backend_impl.inc: define CLDHASHRT_BACKEND before including"
#endif

/*
 * The public header undefines its helper macros at the end of the include
 * (single-header heritage), so the block body re-declares the few it needs.
 */
#ifndef CLDHASHRT_H_JOIN
#define CLDHASHRT_JOIN_I(a, b) a##b
#define CLDHASHRT_H_JOIN(a, b) CLDHASHRT_JOIN_I(a, b)
#endif
#ifndef CLDHASHRT_H_CALL_DIFFV2
/*
 * Always call the extern "C" dispatcher entry points (cldiffv2_fast8, ...):
 * they exist in every build - hosted or freestanding, C or C++ - unlike the
 * header's C++ template wrappers, which are hosted-C++-only.
 *
 * P1: the cldhash keystream uses the CANONICAL fixed 16-lane clddiffv2
 * generator (cldiffv2_fast*_fixed16), independent of any compile-time
 * lane configuration - digests are identical in every backend and build.
 */
#define CLDHASHRT_V2F16_I(SFX) cldiffv2_fast##SFX##_fixed16
#define CLDHASHRT_V2F16(SFX) CLDHASHRT_V2F16_I(SFX)
#define CLDHASHRT_H_CALL_DIFFV2(SFX, TYPE, P, G, W, X, OUT) \
        CLDHASHRT_V2F16(SFX)((P), (G), (W), (X), (OUT))
#define CLDHASHRT_H_CALL_DIFFV3(SFX, TYPE, P, G, W, X) \
        CLDHASHRT_H_JOIN(cldiffv3_fast, SFX)((P), (G), (W), (X))
#endif

/* Backend-prefixed kernel name: cldhashrt_<backend>_<base><width>. */
#define CLDHASHRT_FN_I(BASE, WIDTH, BACKEND) cldhashrt_##BACKEND##_##BASE##WIDTH
#define CLDHASHRT_FN_X(BASE, WIDTH, BACKEND) CLDHASHRT_FN_I(BASE, WIDTH, BACKEND)
#define CLDHASHRT_FN(BASE, WIDTH) CLDHASHRT_FN_X(BASE, WIDTH, CLDHASHRT_BACKEND)

#define CLDHASHRT_H_DEFINE_DIFF_ADAPTER(SFX, TYPE)                            \
    static inline void CLDHASHRT_H_JOIN(cldhash_call_diffv2, SFX)(            \
        TYPE* p, TYPE* g, TYPE* w, TYPE* x, TYPE* out)                      \
    {                                                                       \
        CLDHASHRT_H_CALL_DIFFV2(SFX, TYPE, p, g, w, x, out);                  \
    }                                                                       \
                                                                            \
    static inline TYPE CLDHASHRT_H_JOIN(cldhash_call_diffv3, SFX)(            \
        TYPE* p, TYPE* g, TYPE* w, TYPE* x)                                \
    {                                                                       \
        return CLDHASHRT_H_CALL_DIFFV3(SFX, TYPE, p, g, w, x);                \
    }

CLDHASHRT_H_DEFINE_DIFF_ADAPTER(8, uint8_t)
CLDHASHRT_H_DEFINE_DIFF_ADAPTER(16, uint16_t)
CLDHASHRT_H_DEFINE_DIFF_ADAPTER(32, uint32_t)
CLDHASHRT_H_DEFINE_DIFF_ADAPTER(64, uint64_t)

#ifndef CLDHASHRT_H_MUL
#define CLDHASHRT_H_MUL(TYPE, A, B) \
    ((TYPE)((uint64_t)(A) * (uint64_t)(B)))
#endif

#define CLDHASHRT_H_DEFINE_BLOCK_API(SFX, TYPE)                               \
    extern bool CLDHASHRT_FN(cldhash_init_block, SFX)(             \
        CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* blk,                             \
        size_t n,                                                           \
        size_t block_index,                                                 \
        size_t layer,                                                       \
        size_t pad_bytes)                                                   \
    {                                                                       \
        if (!blk || n > CLDHASHRT_H_BLOCK_SIZE)                               \
            return false;                                                   \
                                                                            \
        const size_t unit_bytes = CLDHASHRT_H_BLOCK_SIZE * sizeof(TYPE);      \
        if (block_index > (size_t)-1 / unit_bytes)                          \
            return false;                                                   \
                                                                            \
        const size_t total_bytes = n * sizeof(TYPE);                        \
        const size_t byte_size =                                            \
            total_bytes > pad_bytes ? total_bytes - pad_bytes : 0U;         \
                                                                            \
        blk->offset = block_index * unit_bytes;                             \
        blk->realsize = byte_size;                                          \
        const uint64_t seed = cldhash_mix_seed64(                           \
            (uint64_t)block_index, (uint64_t)byte_size, (uint64_t)layer);   \
        if (sizeof(TYPE) == 1U) {                                           \
            blk->p = (TYPE)seed;                                            \
            blk->g = (TYPE)(seed >> 8);                                     \
            blk->w = (TYPE)(seed >> 16);                                    \
            blk->x = (TYPE)(seed >> 24);                                    \
        } else if (sizeof(TYPE) == 2U) {                                    \
            blk->p = (TYPE)seed;                                            \
            blk->g = (TYPE)(seed >> 16);                                    \
            blk->w = (TYPE)(seed >> 32);                                    \
            blk->x = (TYPE)(seed >> 48);                                    \
        } else if (sizeof(TYPE) == 4U) {                                    \
            blk->p = (TYPE)seed;                                            \
            blk->g = (TYPE)(seed >> 32);                                    \
            blk->w = (TYPE)(seed >> 8);                                     \
            blk->x = (TYPE)(seed >> 24);                                    \
        } else {                                                            \
            blk->p = (TYPE)seed;                                            \
            blk->g = (TYPE)cldhash_rotl64_small(seed, 21U);                 \
            blk->w = (TYPE)(seed ^ cldhash_rotl64_small(seed, 42U));        \
            blk->x = (TYPE)(seed ^ cldhash_rotl64_small(seed, 7U));         \
        }                                                                   \
                                                                            \
        for (size_t i = 0; i < CLDHASHRT_H_SALT_SIZE; ++i) {                  \
            blk->salt[i] = CLDHASHRT_H_JOIN(cldhash_call_diffv3, SFX)(        \
                &blk->p, &blk->g, &blk->w, &blk->x);                       \
        }                                                                   \
                                                                            \
        return true;                                                        \
    }                                                                       \
                                                                            \
    extern CLDHASHRT_H_JOIN(CLDHashBlock, SFX)*                       \
    CLDHASHRT_FN(cldhash_gen_first_block, SFX)(void)                     \
    {                                                                       \
        CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* blk =                            \
            (CLDHASHRT_H_JOIN(CLDHashBlock, SFX)*)                            \
            cldhash_malloc(sizeof(CLDHASHRT_H_JOIN(CLDHashBlock, SFX)));      \
        if (blk)                                                            \
            cldhash_memset(blk, 0, sizeof(*blk));                           \
        return blk;                                                         \
    }                                                                       \
                                                                            \
    extern void CLDHASHRT_FN(cldhash_free_block, SFX)(             \
        CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* blk)                             \
    {                                                                       \
        cldhash_free(blk);                                                  \
    }                                                                       \
                                                                            \
    extern bool CLDHASHRT_FN(cldhash_gen_next_block, SFX)(         \
        CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* prev,                            \
        const TYPE* block,                                                  \
        size_t n)                                                           \
    {                                                                       \
        if (!prev || !block || n == 0U ||                                   \
            n > CLDHASHRT_H_BLOCK_SIZE)                                       \
            return false;                                                   \
                                                                            \
        prev->offset += prev->realsize;                                     \
        prev->realsize = n * sizeof(TYPE);                                  \
        cldhash_memcpy(prev->block, block, n * sizeof(TYPE));               \
                                                                            \
        if (n < CLDHASHRT_H_BLOCK_SIZE) {                                     \
            cldhash_memset(                                                 \
                prev->block + n,                                            \
                0,                                                          \
                (CLDHASHRT_H_BLOCK_SIZE - n) * sizeof(TYPE));                 \
        }                                                                   \
                                                                            \
        for (size_t i = 0; i < CLDHASHRT_H_SALT_SIZE; ++i) {                  \
            prev->salt[i] ^= CLDHASHRT_H_JOIN(cldhash_call_diffv3, SFX)(      \
                &prev->p, &prev->g, &prev->w, &prev->x);                   \
        }                                                                   \
                                                                            \
        return true;                                                        \
    }                                                                       \
                                                                            \
    extern bool CLDHASHRT_FN(cldhash_crypt_block, SFX)(             \
        CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* blk,                             \
        const TYPE* src,                                                    \
        size_t n)                                                           \
    {                                                                       \
        if (!blk || !src || n > CLDHASHRT_H_BLOCK_SIZE)                       \
            return false;                                                   \
                                                                            \
        CLDHASHRT_H_JOIN(cldhash_call_diffv2, SFX)(                           \
            &blk->salt[0], &blk->salt[1], &blk->salt[2],                    \
            &blk->salt[3], blk->block);                                     \
                                                                            \
        {                                                                   \
            const unsigned char* src_bytes =                                \
                (const unsigned char*)(const void*)src;                     \
            for (size_t i = 0; i < n; ++i)                                  \
                blk->block[i] ^= CLDHASHRT_H_JOIN(cldhash_load, SFX)(        \
                    src_bytes + i * sizeof(TYPE));                          \
        }                                                                   \
                                                                            \
        /* Tail words (i >= n) keep the keystream: length separation is    \
         * carried by the salt and realsize, and the tail retains entropy. */\
        return true;                                                        \
    }                                                                       \
                                                                            \
    extern bool CLDHASHRT_FN(cldhash_compress_block, SFX)(          \
        const CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* blk,                       \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) out)                        \
    {                                                                       \
        if (!blk || !out)                                                   \
            return false;                                                   \
                                                                            \
        const unsigned W = (unsigned)(sizeof(TYPE) * 8U);                   \
        const unsigned KeyShift = W / 3U + 2U;                              \
        const size_t OutWords = CLDHASHRT_H_HASH_BYTES / sizeof(TYPE);        \
        const size_t SubBlocks = OutWords / 4U;                             \
        const size_t SubBlockSize = CLDHASHRT_H_BLOCK_SIZE / SubBlocks;       \
        const size_t PointsCount = SubBlockSize / 4U;                       \
        const TYPE* bdata = blk->block;                                     \
                                                                            \
        TYPE c0 = blk->salt[0];                                             \
        TYPE c1 = blk->salt[1];                                             \
        TYPE c2 = blk->salt[2];                                             \
        TYPE c3 = blk->salt[3];                                             \
                                                                            \
        for (size_t i = 0; i < CLDHASHRT_H_BLOCK_SIZE / 4U; ++i) {             \
            const size_t idx = i * 4U;                                      \
            c0 = (TYPE)(c0 + bdata[idx + 0U]);                              \
            c1 = (TYPE)(c1 + bdata[idx + 1U]);                              \
            c2 = (TYPE)(c2 + bdata[idx + 2U]);                              \
            c3 = (TYPE)(c3 + bdata[idx + 3U]);                              \
        }                                                                   \
                                                                            \
        const TYPE carry0 = c0;                                             \
        const TYPE carry1 = c1;                                             \
        const TYPE carry2 = c2;                                             \
        const TYPE carry3 = c3;                                             \
        const uint64_t size_wide = (uint64_t)blk->realsize;                 \
        const TYPE rsize_mix = (TYPE)(size_wide ^                         \
            (size_wide >> (sizeof(TYPE) * 4U)));                            \
                                                                            \
        for (size_t s = 0; s < SubBlocks; ++s) {                            \
            const TYPE* sub = &bdata[s * SubBlockSize];                     \
            TYPE key = (TYPE)(rsize_mix ^ (TYPE)blk->offset ^ (TYPE)s);     \
            TYPE p0 = 0, p1 = 0, p2 = 0, p3 = 0;                            \
                                                                            \
            for (size_t i = 0; i < PointsCount - 1U; ++i) {                 \
                const size_t idx0 = i * 4U;                                 \
                const size_t idx1 = idx0 + 4U;                              \
                const TYPE v0_0 = sub[idx0 + 0U];                           \
                const TYPE v0_1 = sub[idx0 + 1U];                           \
                const TYPE v0_2 = sub[idx0 + 2U];                           \
                const TYPE v0_3 = sub[idx0 + 3U];                           \
                const TYPE v1_0 = sub[idx1 + 0U];                           \
                const TYPE v1_1 = sub[idx1 + 1U];                           \
                const TYPE v1_2 = sub[idx1 + 2U];                           \
                const TYPE v1_3 = sub[idx1 + 3U];                           \
                                                                            \
                key = (TYPE)(key + CLDHASHRT_H_JOIN(cldhash_vec4_len, SFX)(   \
                    (TYPE)(v1_0 - v0_0),                                    \
                    (TYPE)(v1_1 - v0_1),                                    \
                    (TYPE)(v1_2 - v0_2),                                    \
                    (TYPE)(v1_3 - v0_3)));                                   \
                key ^= (TYPE)(key >> KeyShift);                             \
                                                                            \
                p0 = (TYPE)(p0 + CLDHASHRT_H_MUL(TYPE,                        \
                    (TYPE)(v0_0 ^ carry0),                                  \
                    (TYPE)(v1_0 | (TYPE)1U)));                              \
                p1 = (TYPE)(p1 + CLDHASHRT_H_MUL(TYPE,                        \
                    (TYPE)(v0_1 ^ carry1),                                  \
                    (TYPE)(v1_1 | (TYPE)1U)));                              \
                p2 = (TYPE)(p2 + CLDHASHRT_H_MUL(TYPE,                        \
                    (TYPE)(v0_2 ^ carry2),                                  \
                    (TYPE)(v1_2 | (TYPE)1U)));                              \
                p3 = (TYPE)(p3 + CLDHASHRT_H_MUL(TYPE,                        \
                    (TYPE)(v0_3 ^ carry3),                                  \
                    (TYPE)(v1_3 | (TYPE)1U)));                              \
            }                                                               \
                                                                            \
            key = CLDHASHRT_H_JOIN(cldhash_rotl, SFX)(key);                   \
                                                                            \
            TYPE h0 = (TYPE)(out[s * 4U + 0U] ^                             \
                (CLDHASHRT_H_MUL(TYPE, p0, (TYPE)(carry0 | (TYPE)1U)) ^ key));\
            TYPE h1 = (TYPE)(out[s * 4U + 1U] ^                             \
                (CLDHASHRT_H_MUL(TYPE, p1, (TYPE)(carry1 | (TYPE)1U)) ^       \
                 CLDHASHRT_H_JOIN(cldhash_rotl, SFX)(key)));                  \
            TYPE h2 = (TYPE)(out[s * 4U + 2U] ^                             \
                (CLDHASHRT_H_MUL(TYPE, p2, (TYPE)(carry2 | (TYPE)1U)) ^       \
                 CLDHASHRT_H_JOIN(cldhash_rotl, SFX)(                        \
                     (TYPE)(key ^ (TYPE)blk->offset))));                    \
            TYPE h3 = (TYPE)(out[s * 4U + 3U] ^                             \
                (CLDHASHRT_H_MUL(TYPE, p3, (TYPE)(carry3 | (TYPE)1U)) ^       \
                 CLDHASHRT_H_JOIN(cldhash_rotl, SFX)(                        \
                     (TYPE)(key ^ rsize_mix))));                            \
                                                                            \
            const TYPE s0 = h0, s1 = h1, s2 = h2, s3 = h3;                 \
                                                                            \
            (void)CLDHASHRT_H_JOIN(cldhash_call_diffv3, SFX)(                 \
                &h0, &h1, &h2, &h3);                                       \
            (void)CLDHASHRT_H_JOIN(cldhash_call_diffv3, SFX)(                 \
                &h0, &h1, &h2, &h3);                                       \
                                                                            \
            out[s * 4U + 0U] ^= (TYPE)(h0 + s0);                            \
            out[s * 4U + 1U] ^= (TYPE)(h1 + s1);                            \
            out[s * 4U + 2U] ^= (TYPE)(h2 + s2);                            \
            out[s * 4U + 3U] ^= (TYPE)(h3 + s3);                            \
        }                                                                   \
                                                                            \
        /* Final avalanche pass (W < 64 only): per-word post-mix with a     \
         * forward chain (P2). Without it the narrow widths show a          \
         * ~0.22-0.28 MSB flip probability because the triangular          \
         * T-function rounds do not carry high-bit differences downward;   \
         * sequential (in-place) chaining propagates each word's           \
         * difference into all later words. u64 is left untouched (already  \
         * ~0.50). */                                                      \
        if (sizeof(TYPE) < 8U) {                                           \
            size_t wi;                                                     \
            for (wi = 0; wi < OutWords; ++wi)                              \
                out[wi] = CLDHASHRT_H_JOIN(cldhash_postmix, SFX)(out[wi]);  \
            for (wi = 0; wi < OutWords; ++wi)                              \
                out[wi] ^= CLDHASHRT_H_JOIN(cldhash_rotl, SFX)(             \
                    out[wi == 0U ? OutWords - 1U : wi - 1U]);               \
        }                                                                   \
                                                                            \
        return true;                                                        \
    }                                                                       \
                                                                            \
    extern bool CLDHASHRT_FN(cldhash_process_block, SFX)(           \
        CLDHASHRT_H_JOIN(CLDHashBlock, SFX)* blk,                             \
        const TYPE* src,                                                    \
        size_t n,                                                           \
        CLDHASHRT_H_JOIN(CLDHashBlockResult, SFX) out)                        \
    {                                                                       \
        if (!blk || !src || !out)                                           \
            return false;                                                   \
                                                                            \
        cldhash_memset(out, 0, CLDHASHRT_H_HASH_BYTES);                       \
                                                                            \
        if (!CLDHASHRT_FN(cldhash_crypt_block, SFX)(blk, src, n))         \
            return false;                                                   \
                                                                            \
        return CLDHASHRT_FN(cldhash_compress_block, SFX)(blk, out);       \
    }

    CLDHASHRT_H_DEFINE_BLOCK_API(8, uint8_t)
    CLDHASHRT_H_DEFINE_BLOCK_API(16, uint16_t)
    CLDHASHRT_H_DEFINE_BLOCK_API(32, uint32_t)
    CLDHASHRT_H_DEFINE_BLOCK_API(64, uint64_t)

#undef CLDHASHRT_FN
#undef CLDHASHRT_FN_X
#undef CLDHASHRT_FN_I
#undef CLDHASHRT_V2F16
#undef CLDHASHRT_V2F16_I
