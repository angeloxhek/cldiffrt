/*
 * CLDiffRT - Backend implementation body (shared by all ISA backends).
 *
 * Purpose:
 *   Verbatim port of the mathematical kernels of the original single-header
 *   cldiff.h (v1 / cldiffv2 / cldiffv3, widths u8/u16/u32/u64) in a form
 *   that can be instantiated once per backend translation unit. THIS FILE
 *   IS NOT STANDALONE: the including backend unit must define
 *       #define CLDIFFRT_BACKEND <scalar|sse2|avx2|avx512>
 *   before the #include, and may predefine CLDIFF_H_NOSIMD /
 *   CLDIFF_H_NOAVX to cap the v2 SIMD lane width.
 *
 * Role in the cldiffrt architecture:
 *   src/cldiffrt_scalar.c, src/cldiffrt_sse2.c, src/cldiffrt_avx2.c and
 *   src/cldiffrt_avx512.c each include this body compiled with their own
 *   instruction flags (-mno-sse2 / -msse2 / -mavx2 / -mavx512f...). The
 *   exported kernels get backend-prefixed names via CLDIFFRT_FN so that
 *   all four units can be linked into a single library.
 *
 * Mathematical guarantees:
 *   Formulas, rounds, shift distances and constants are byte-for-byte the
 *   original cldiff.h code (including the upstream P1-P8 changeset: the
 *   uint16-safe CLDIFF_H_MUL wrapping multiply and the fixed 16-lane
 *   cldiffv2_fast*_fixed16 kernels used by the cldhash keystream) - only
 *   the exported symbol names differ. Every backend therefore produces
 *   bit-identical streams.
 *
 * Compilation requirements:
 *   - C11 or C++17/20; freestanding-safe (-ffreestanding -nostdinc with
 *     tests/freestanding_prelude.h supplying the C headers).
 *   - No inline assembly, no intrinsics, no CPUID anywhere in this file:
 *     SIMD width comes solely from the ISA flags of the translation unit.
 *
 * Compatibility:
 *   - C and C++ (the body avoids _Generic and all C-only constructs that
 *     would break under a C++ compiler).
 */

#ifndef CLDIFFRT_BACKEND_DEFINED
#error "cldiffrt_backend_impl.inc: define CLDIFFRT_BACKEND before including"
#endif

/* Fixed v2 block size - identical to the original CLDIFF_H_V2_BLOCK_SIZE. */
#define CLDIFF_H_V2_BLOCK_SIZE 512

/* Backend-prefixed kernel name: cldiffrt_<backend>_<base><width>. */
#define CLDIFFRT_FN_I(BASE, WIDTH, BACKEND) cldiffrt_##BACKEND##_##BASE##WIDTH
#define CLDIFFRT_FN_X(BASE, WIDTH, BACKEND) CLDIFFRT_FN_I(BASE, WIDTH, BACKEND)
#define CLDIFFRT_FN(BASE, WIDTH) CLDIFFRT_FN_X(BASE, WIDTH, CLDIFFRT_BACKEND)
/* Backend-prefixed v2 kernel name with lane-variant suffix:
 *   cldiffrt_<backend>_cldiffv2_fast<width>            (VSUFFIX empty)
 *   cldiffrt_<backend>_cldiffv2_fast<width>_fixed16    (canonical 16 lanes) */
#define CLDIFFRT_FN_V2_I(SUFFIX, VSUFFIX, BACKEND) cldiffrt_##BACKEND##_cldiffv2_fast##SUFFIX##VSUFFIX
#define CLDIFFRT_FN_V2_X(SUFFIX, VSUFFIX, BACKEND) CLDIFFRT_FN_V2_I(SUFFIX, VSUFFIX, BACKEND)
#define CLDIFFRT_FN_V2(SUFFIX, VSUFFIX) CLDIFFRT_FN_V2_X(SUFFIX, VSUFFIX, CLDIFFRT_BACKEND)


#ifdef CLDIFF_H_NORESTRICT
#define CLDIFF_H_RESTRICT
#elif defined(_MSC_VER)
#define CLDIFF_H_RESTRICT __restrict
#elif defined(__GNUC__) || defined(__clang__)
#define CLDIFF_H_RESTRICT __restrict__
#else
#define CLDIFF_H_RESTRICT
#endif

#ifdef CLDIFF_H_NOFORCEINLINE
#define CLDIFF_H_FORCEINLINE inline
#elif defined(_MSC_VER)
#define CLDIFF_H_FORCEINLINE __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define CLDIFF_H_FORCEINLINE __attribute__((always_inline)) inline
#else
#define CLDIFF_H_FORCEINLINE inline
#endif

#if defined(__cplusplus) && __cplusplus >= 201402L
#define CLDIFF_H_CONSTEXPR constexpr
#else
#define CLDIFF_H_CONSTEXPR
#endif

#if defined(__GNUC__) || defined(__clang__)
#define CLDIFF_H_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define CLDIFF_H_UNLIKELY(x) (x)
#endif

/*
 * cldiffrt pins the v2 lane geometry to the reference AVX2 configuration
 * of the original cldiff (8 lanes, 32-byte alignment) in EVERY backend.
 *
 * The original header derived CLDIFF_H_V2_LANES from compile-time ISA
 * macros (1/4/8/16). Because the v2 feed-forward state folds exactly
 * LANES lane states (fp/fg/fw/fx loop), a per-backend lane count would
 * make the post-block state - and therefore every subsequent cldiffv2/v3
 * stream - differ between backends. cldiffrt guarantees bit-identical
 * output across Scalar/SSE2/AVX2/AVX-512, so the lane geometry is part
 * of the fixed specification here. 8 lanes is the configuration of the
 * upstream reference results (Xeon E5-2670 v3 / AVX2 test vectors).
 * The ISA flags of the translation unit still control instruction
 * selection and vectorization; they no longer change the math.
 */
#define CLDIFF_H_USE_AVX512 0
#define CLDIFF_H_USE_AVX 1
#define CLDIFF_H_USE_SSE2 1
#define CLDIFF_H_V2_LANES 8
#define CLDIFF_H_V2_ALIGN 32

#if defined(CLDIFF_H_NOSIMD)
#if defined(_MSC_VER)
#define CLDIFF_H_SIMD_LOOP __pragma(loop(no_vector))
#elif defined(__clang__)
#define CLDIFF_H_SIMD_LOOP _Pragma("clang loop vectorize(disable) interleave(disable)")
#elif defined(__GNUC__) && (__GNUC__ >= 14)
#define CLDIFF_H_SIMD_LOOP _Pragma("GCC novector")
#else
#define CLDIFF_H_SIMD_LOOP
#endif
#elif defined(_MSC_VER)
#define CLDIFF_H_SIMD_LOOP __pragma(loop(ivdep))
#elif defined(__clang__)
#define CLDIFF_H_SIMD_LOOP _Pragma("clang loop vectorize(enable)")
#elif defined(__GNUC__)
#define CLDIFF_H_SIMD_LOOP _Pragma("GCC ivdep")
#else
#define CLDIFF_H_SIMD_LOOP
#endif

#define CLDIFF_H_ROTL_C(TYPE, VAL, S, BITS) \
    ((TYPE)((((TYPE)(VAL)) << (S)) | (((TYPE)(VAL)) >> ((BITS) - (S)))))
/* Wrapping multiply with no signed-overflow UB: operands widen to uint64_t
 * (exact for every width <= 64), the cast back keeps the low bits - the
 * results are identical to the historical wrap-around multiplications.
 * This is the upstream cldiff.h CLDIFF_H_MUL fix (bit-for-bit neutral). */
#define CLDIFF_H_MUL(TYPE, A, B) ((TYPE)((uint64_t)(A) * (uint64_t)(B)))
#define CLDIFF_H_ROTR_C(TYPE, VAL, S, BITS) \
    ((TYPE)((((TYPE)(VAL)) >> (S)) | (((TYPE)(VAL)) << ((BITS) - (S)))))

#if defined(_MSC_VER)
#define CLDIFF_H_ALIGNED_V2 __declspec(align(CLDIFF_H_V2_ALIGN))
#elif defined(__GNUC__) || defined(__clang__)
#define CLDIFF_H_ALIGNED_V2 __attribute__((aligned(CLDIFF_H_V2_ALIGN)))
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define CLDIFF_H_ALIGNED_V2 _Alignas(CLDIFF_H_V2_ALIGN)
#else
#define CLDIFF_H_ALIGNED_V2
#endif

#define CLDIFF_STEP(SUFFIX, TYPE, MASK, N) do { \
        TYPE n_val = (TYPE)(N); \
        TYPE u_rot = (TYPE)(cldiff_rotr_##SUFFIX(u, (unsigned int)((t ^ k) & (MASK))) + n_val); \
        TYPE i_mid = (TYPE)(i + j); \
        TYPE j_mid = (TYPE)((j + k) ^ cldiff_rotr_##SUFFIX(i_mid, shift_b)); \
        k = (TYPE)(((k + i_mid) + ((~j_mid ^ c2) | c1)) ^ n_val); \
        i = (TYPE)(i_mid ^ u_rot); \
        j = (TYPE)(j_mid ^ ~u_rot); \
        u = (TYPE)((u_rot + ((~i_mid ^ c2) | c1) + j_mid) ^ k); \
        t = (TYPE)(t ^ u); \
    } while (0)

/* cldiffv2 kernel with an explicit algorithmic lane count: LANES is part
 * of the math (the feed-forward fold sums exactly LANES lane states), and
 * VSUFFIX disambiguates the exported names - empty for the default
 * 8-lane reference configuration, "_fixed16" for the fixed 16-lane
 * canonical variant that the cldhash keystream uses (upstream cldiff.h
 * P1: hash values must not depend on compile-time lane selection).
 * The ISA flags of the translation unit only affect code generation. */
#define CLDIFF_DEFINE_V2_FAST_FUNC(SUFFIX, TYPE, MASK, LANES, VSUFFIX) \
    extern void CLDIFFRT_FN_V2(SUFFIX, VSUFFIX)( \
        TYPE* CLDIFF_H_RESTRICT pp, \
        TYPE* CLDIFF_H_RESTRICT gp, \
        TYPE* CLDIFF_H_RESTRICT wp, \
        TYPE* CLDIFF_H_RESTRICT xp, \
        TYPE* CLDIFF_H_RESTRICT out_ptr \
    ) { \
        const unsigned int bits = sizeof(TYPE) * 8; \
        const TYPE c1 = (TYPE)1; \
        const TYPE c2 = (TYPE)2; \
        const TYPE c3 = (TYPE)3; \
        const TYPE c5 = (TYPE)5; \
        const TYPE low_mask = (TYPE)((TYPE)0xF & (TYPE)(MASK)); \
        const unsigned int half_shift = (unsigned int)(((MASK) >> 1) + 1); \
        const unsigned int q_shift = (unsigned int)(((MASK) >> 2) + 1); \
        const unsigned int shift_a = (unsigned int)(5 & (MASK)); \
        const unsigned int shift_b = (unsigned int)(7 & (MASK)); \
        const unsigned int shift_c = (unsigned int)((half_shift - 1) & (MASK)); \
        const unsigned int shift_d = (unsigned int)((q_shift + 3) & (MASK)); \
        TYPE p0 = *pp; \
        TYPE g0 = *gp; \
        TYPE w0 = *wp; \
        TYPE x0 = *xp; \
        TYPE p = (TYPE)(p0 + (CLDIFF_H_MUL(TYPE, p0, p0) | c5)); \
        TYPE w = (TYPE)(w0 + (CLDIFF_H_MUL(TYPE, w0, w0) | c5)); \
        TYPE g = (TYPE)((g0 + ((p0 ^ x0) | c1)) ^ cldiff_rotl_##SUFFIX(w, shift_a) ^ c3); \
        TYPE x = (TYPE)((x0 + ((g0 ^ w0) | c5)) ^ cldiff_rotr_##SUFFIX(p, shift_b)); \
        TYPE i = (TYPE)((p ^ g) + (w ^ x)); \
        TYPE j = (TYPE)(cldiff_rotr_##SUFFIX(p, shift_b) ^ cldiff_rotr_##SUFFIX(g, shift_a) ^ cldiff_rotl_##SUFFIX(w, q_shift) ^ x); \
        TYPE k = (TYPE)(cldiff_rotl_##SUFFIX((TYPE)(p ^ x), (unsigned int)(((p ^ w) & low_mask) | c1)) + cldiff_rotl_##SUFFIX((TYPE)(g ^ w), (unsigned int)c3)); \
        TYPE t = (TYPE)(((i ^ j) & low_mask) + c5); \
        TYPE u = (TYPE)(cldiff_rotr_##SUFFIX(p, shift_a) ^ cldiff_rotl_##SUFFIX(g, shift_b) ^ cldiff_rotr_##SUFFIX(w, shift_c) ^ i); \
        CLDIFF_STEP(SUFFIX, TYPE, MASK, (j + k) ^ (w + x)); \
        CLDIFF_STEP(SUFFIX, TYPE, MASK, CLDIFF_H_MUL(TYPE, t, t) + (j ^ p ^ u) - (g ^ x)); \
        TYPE mix = (TYPE)((u + j) ^ cldiff_rotr_##SUFFIX(i, (unsigned int)((p ^ k ^ x) & (MASK)))); \
        mix = CLDIFF_H_MUL(TYPE, (TYPE)(mix ^ (mix >> half_shift)), (TYPE)(((i ^ j ^ w ^ g) ^ c2) | c1)); \
        mix = (TYPE)(mix ^ (mix >> shift_b)); \
        mix = CLDIFF_H_MUL(TYPE, (TYPE)(mix ^ (mix >> half_shift)), (TYPE)(((k ^ u ^ p ^ x) ^ c2) | c1)); \
        mix = (TYPE)(mix ^ (mix >> half_shift)); \
        TYPE i0 = (TYPE)(i ^ mix); \
        TYPE j0 = (TYPE)(j + cldiff_rotl_##SUFFIX(mix, q_shift)); \
        TYPE k0 = (TYPE)(k ^ cldiff_rotr_##SUFFIX(mix, shift_a)); \
        TYPE u0 = (TYPE)(u + cldiff_rotl_##SUFFIX((TYPE)(mix ^ t), shift_c)); \
        CLDIFF_H_ALIGNED_V2 TYPE sp[LANES]; \
        CLDIFF_H_ALIGNED_V2 TYPE sg[LANES]; \
        CLDIFF_H_ALIGNED_V2 TYPE sw[LANES]; \
        CLDIFF_H_ALIGNED_V2 TYPE sx[LANES]; \
        CLDIFF_H_SIMD_LOOP \
        for (size_t l = 0; l < LANES; ++l) { \
            unsigned int sa = (unsigned int)(((l * 7) + 1) & (MASK)); \
            unsigned int sb = (unsigned int)(((l * 5) + 3) & (MASK)); \
            TYPE lc = (TYPE)((l + 1) * c5); \
            TYPE ml = (TYPE)(CLDIFF_H_MUL(TYPE, (TYPE)(i0 + lc), (TYPE)((j0 ^ lc) | c5)) ^ cldiff_rotl_##SUFFIX(k0, sa)); \
            ml = (TYPE)(ml ^ (ml >> half_shift)); \
            sp[l] = (TYPE)(i0 ^ ml ^ cldiff_rotr_##SUFFIX(u0, sb)); \
            sg[l] = (TYPE)(j0 + ml + cldiff_rotl_##SUFFIX(u0, sa)); \
            sw[l] = (TYPE)((k0 ^ cldiff_rotr_##SUFFIX(ml, sb)) + lc); \
            sx[l] = (TYPE)((u0 ^ ml) + cldiff_rotr_##SUFFIX(j0, sa) + lc); \
        } \
        for (size_t blk = 0; blk < CLDIFF_H_V2_BLOCK_SIZE; blk += LANES) { \
            TYPE* CLDIFF_H_RESTRICT dst = out_ptr + blk; \
            CLDIFF_H_SIMD_LOOP \
            for (size_t l = 0; l < LANES; ++l) { \
                TYPE lp = sp[l]; \
                TYPE lg = sg[l]; \
                TYPE lw = sw[l]; \
                TYPE lx = sx[l]; \
                lp = (TYPE)(lp + lg); \
                lw = (TYPE)(lw + lx); \
                lg = (TYPE)(CLDIFF_H_ROTL_C(TYPE, lg, shift_a, bits) ^ lw); \
                lx = (TYPE)(CLDIFF_H_ROTR_C(TYPE, lx, shift_b, bits) ^ lp); \
                TYPE chi0 = (TYPE)(~lg & lw); \
                TYPE chi1 = (TYPE)(~lx & lp); \
                lp = (TYPE)((lp ^ chi0) + lw); \
                lw = (TYPE)((lw ^ chi1) + lg); \
                lg = (TYPE)(CLDIFF_H_ROTL_C(TYPE, lg, q_shift, bits) + lp); \
                lx = (TYPE)(CLDIFF_H_ROTL_C(TYPE, lx, shift_c, bits) ^ lw); \
                sp[l] = lp; \
                sg[l] = lg; \
                sw[l] = lw; \
                sx[l] = lx; \
                TYPE res = (TYPE)((lp ^ lx) + CLDIFF_H_ROTR_C(TYPE, lg ^ lw, shift_d, bits)); \
                res = (TYPE)(res ^ (res >> half_shift)); \
                dst[l] = res; \
            } \
        } \
        TYPE fp = i0, fg = j0, fw = k0, fx = u0; \
        for (size_t l = 0; l < LANES; ++l) { \
            fp = (TYPE)(fp ^ sp[l]); \
            fg = (TYPE)(fg + sg[l]); \
            fw = (TYPE)(fw ^ sw[l]); \
            fx = (TYPE)(fx + sx[l]); \
        } \
        *pp = (TYPE)(p ^ fx ^ cldiff_rotr_##SUFFIX(fp, q_shift)); \
        *gp = (TYPE)(g + fg + cldiff_rotl_##SUFFIX(fw, shift_a)); \
        *wp = (TYPE)(w ^ fw ^ cldiff_rotl_##SUFFIX(fg, shift_c)); \
        *xp = (TYPE)(x + fx + cldiff_rotr_##SUFFIX(fp, shift_b)); \
    }

#define CLDIFF_DEFINE_FUNC(SUFFIX, TYPE, MASK) \
    static CLDIFF_H_FORCEINLINE TYPE cldiff_rotr_##SUFFIX(TYPE val, unsigned int shift) { \
        const unsigned int bits = sizeof(TYPE) * 8; \
        shift &= (bits - 1); \
        return (TYPE)((val >> shift) | (val << ((bits - shift) & (bits - 1)))); \
    } \
    static CLDIFF_H_FORCEINLINE TYPE cldiff_rotl_##SUFFIX(TYPE val, unsigned int shift) { \
        const unsigned int bits = sizeof(TYPE) * 8; \
        shift &= (bits - 1); \
        return (TYPE)((val << shift) | (val >> ((bits - shift) & (bits - 1)))); \
    } \
    extern TYPE CLDIFFRT_FN(cldiff_fast, SUFFIX)(TYPE* CLDIFF_H_RESTRICT pp, TYPE* CLDIFF_H_RESTRICT gp) { \
        const TYPE c0 = (TYPE)0; \
        const TYPE c1 = (TYPE)1; \
        const TYPE c2 = (TYPE)2; \
        const TYPE c3 = (TYPE)3; \
        const TYPE c5 = (TYPE)5; \
        const TYPE low_mask = (TYPE)((TYPE)0xF & (TYPE)(MASK)); \
        const unsigned int half_shift = (unsigned int)(((MASK) >> 1) + 1); \
        const unsigned int shift_a = (unsigned int)(5 & (MASK)); \
        const unsigned int shift_b = (unsigned int)(7 & (MASK)); \
        TYPE p = (TYPE)(*pp + (CLDIFF_H_MUL(TYPE, *pp, *pp) | c5)); \
        TYPE g = *gp; \
        TYPE i = (TYPE)(p ^ g); \
        TYPE j = (TYPE)(cldiff_rotr_##SUFFIX(p, shift_b) ^ cldiff_rotr_##SUFFIX(g, shift_a)); \
        TYPE k = (TYPE)(cldiff_rotl_##SUFFIX(p, (unsigned int)((p & low_mask) | c1)) + cldiff_rotl_##SUFFIX(g, (unsigned int)c3)); \
        TYPE t = (TYPE)(((p ^ g) & low_mask) + c5); \
        TYPE u = (TYPE)(cldiff_rotr_##SUFFIX(p, shift_a) ^ cldiff_rotl_##SUFFIX(g, shift_b) ^ i); \
        CLDIFF_STEP(SUFFIX, TYPE, MASK, j + k); \
        CLDIFF_STEP(SUFFIX, TYPE, MASK, CLDIFF_H_MUL(TYPE, t, t) + (j ^ p ^ u) - g); \
        *pp = p; \
        *gp = (TYPE)( \
            cldiff_rotl_##SUFFIX( \
                (TYPE)(cldiff_rotl_##SUFFIX(i, shift_a) ^ u ^ j), \
                (unsigned int)((k >> shift_a) & (MASK)) \
            ) ^ (cldiff_rotr_##SUFFIX(g, shift_b) + (p ^ k)) \
        ); \
        TYPE mask1 = (TYPE)(c0 - ((g >> shift_a) & c1)); \
        TYPE m1 = (TYPE)((mask1 & ~p) | (~mask1 & (p - c1))); \
        TYPE mask2 = (TYPE)(c0 - ((p >> shift_b) & c1)); \
        TYPE m2 = (TYPE)((mask2 & ~g) | (~mask2 & (g - c1))); \
        TYPE res = (TYPE)((u + j) ^ cldiff_rotr_##SUFFIX(i, (unsigned int)((p ^ k) & (MASK)))); \
        res = (TYPE)(res ^ (res >> half_shift)); \
        res = CLDIFF_H_MUL(TYPE, res, (TYPE)(((m1 ^ m2 ^ k) ^ c2) | c1)); \
        res = (TYPE)(res ^ (res >> shift_b)); \
        res = (TYPE)(res ^ (res >> half_shift)); \
        return res; \
    } \
    static CLDIFF_H_FORCEINLINE TYPE CLDIFFRT_FN(cldiff, SUFFIX)(TYPE* CLDIFF_H_RESTRICT pp, TYPE* CLDIFF_H_RESTRICT gp) { \
        if (CLDIFF_H_UNLIKELY((!pp) | (!gp))) return (TYPE)0; \
        return CLDIFFRT_FN(cldiff_fast, SUFFIX)(pp, gp); \
    } \
    CLDIFF_DEFINE_V2_FAST_FUNC(SUFFIX, TYPE, MASK, CLDIFF_H_V2_LANES, ) \
    static CLDIFF_H_FORCEINLINE void CLDIFFRT_FN(cldiffv2, SUFFIX)( \
        TYPE* CLDIFF_H_RESTRICT pp, \
        TYPE* CLDIFF_H_RESTRICT gp, \
        TYPE* CLDIFF_H_RESTRICT wp, \
        TYPE* CLDIFF_H_RESTRICT xp, \
        TYPE* CLDIFF_H_RESTRICT out_ptr \
    ) { \
        if (!pp || !gp || !wp || !xp || !out_ptr) return; \
        CLDIFFRT_FN(cldiffv2_fast, SUFFIX)(pp, gp, wp, xp, out_ptr); \
    } \
    extern TYPE CLDIFFRT_FN(cldiffv3_fast, SUFFIX)( \
        TYPE* CLDIFF_H_RESTRICT pp, \
        TYPE* CLDIFF_H_RESTRICT gp, \
        TYPE* CLDIFF_H_RESTRICT wp, \
        TYPE* CLDIFF_H_RESTRICT xp \
    ) { \
        const TYPE c1 = (TYPE)1; \
        const TYPE c2 = (TYPE)2; \
        const TYPE c3 = (TYPE)3; \
        const TYPE c5 = (TYPE)5; \
        const unsigned int half_shift = (unsigned int)(((MASK) >> 1) + 1); \
        const unsigned int q_shift = (unsigned int)(((MASK) >> 2) + 1); \
        const unsigned int shift_a = (unsigned int)(5 & (MASK)); \
        const unsigned int shift_b = (unsigned int)(7 & (MASK)); \
        const unsigned int shift_c = (unsigned int)((half_shift - 1) & (MASK)); \
        const unsigned int shift_d = (unsigned int)((q_shift + 3) & (MASK)); \
        TYPE p0 = *pp; \
        TYPE g0 = *gp; \
        TYPE w0 = *wp; \
        TYPE x0 = *xp; \
        TYPE s0 = (TYPE)(p0 + (CLDIFF_H_MUL(TYPE, p0, p0) | c5)); \
        TYPE s1 = (TYPE)(g0 ^ cldiff_rotl_##SUFFIX(s0, shift_a) ^ c3); \
        TYPE s2 = (TYPE)(w0 + ((s1 ^ x0) | c1)); \
        TYPE s3 = (TYPE)((x0 + (CLDIFF_H_MUL(TYPE, s2, s2) | c5)) ^ cldiff_rotr_##SUFFIX(p0, shift_b)); \
        for (size_t r = 1; r <= 5; ++r) { \
            TYPE rc = (TYPE)r; \
            s0 = (TYPE)(s0 + s1 + rc); \
            s3 = cldiff_rotl_##SUFFIX((TYPE)(s3 ^ s0), half_shift); \
            s2 = (TYPE)(s2 + s3); \
            s1 = cldiff_rotl_##SUFFIX((TYPE)(s1 ^ s2), shift_d); \
            s0 = (TYPE)(s0 + s1); \
            s3 = cldiff_rotl_##SUFFIX((TYPE)(s3 ^ s0), q_shift); \
            s2 = (TYPE)(s2 + s3 + rc); \
            s1 = cldiff_rotl_##SUFFIX((TYPE)(s1 ^ s2), shift_b); \
            TYPE t0 = (TYPE)(s0 ^ ((~s1) & s2)); \
            TYPE t1 = (TYPE)(s1 ^ ((~s2) & s3)); \
            TYPE t2 = (TYPE)(s2 ^ ((~s3) & s0)); \
            TYPE t3 = (TYPE)(s3 ^ ((~s0) & s1)); \
            s0 = (TYPE)(t0 + (CLDIFF_H_MUL(TYPE, t2, t2) | c5)); \
            s1 = (TYPE)(cldiff_rotl_##SUFFIX(t1, shift_c) ^ t3); \
            s2 = (TYPE)(t2 + (CLDIFF_H_MUL(TYPE, t0, t0) | c1)); \
            s3 = (TYPE)(cldiff_rotr_##SUFFIX(t3, shift_a) + t1); \
        } \
        *pp = (TYPE)(s0 ^ p0 ^ cldiff_rotr_##SUFFIX(s2, q_shift)); \
        *gp = (TYPE)(s1 + g0 + cldiff_rotl_##SUFFIX(s3, shift_a)); \
        *wp = (TYPE)(s2 ^ w0 ^ cldiff_rotl_##SUFFIX(s0, shift_c)); \
        *xp = (TYPE)(s3 + x0 + cldiff_rotr_##SUFFIX(s1, shift_b)); \
        TYPE out_a = (TYPE)((s0 + p0) ^ cldiff_rotl_##SUFFIX((TYPE)(s1 + g0), q_shift)); \
        TYPE out_b = (TYPE)((s2 ^ w0) + cldiff_rotr_##SUFFIX((TYPE)(s3 ^ x0), shift_d)); \
        TYPE res = (TYPE)(out_a ^ (out_b >> half_shift)); \
        res = (TYPE)((res ^ (res >> half_shift)) * ((out_b ^ c2) | c1)); \
        res = (TYPE)(res ^ cldiff_rotl_##SUFFIX(out_a, shift_c) ^ (res >> q_shift)); \
        res = (TYPE)((res ^ (res >> half_shift)) * (((s1 ^ s3 ^ p0 ^ w0) ^ c2) | c1)); \
        res = (TYPE)(res ^ (res >> half_shift)); \
        return res; \
    } \
    static CLDIFF_H_FORCEINLINE TYPE CLDIFFRT_FN(cldiffv3, SUFFIX)( \
        TYPE* CLDIFF_H_RESTRICT pp, \
        TYPE* CLDIFF_H_RESTRICT gp, \
        TYPE* CLDIFF_H_RESTRICT wp, \
        TYPE* CLDIFF_H_RESTRICT xp \
    ) { \
        if (CLDIFF_H_UNLIKELY((!pp) | (!gp) | (!wp) | (!xp))) return (TYPE)0; \
        return CLDIFFRT_FN(cldiffv3_fast, SUFFIX)(pp, gp, wp, xp); \
    }

CLDIFF_DEFINE_FUNC(8, uint8_t, 7)
CLDIFF_DEFINE_FUNC(16, uint16_t, 15)
CLDIFF_DEFINE_FUNC(32, uint32_t, 31)
CLDIFF_DEFINE_FUNC(64, uint64_t, 63)

/* Fixed 16-lane variants (algorithmic lane count pinned at 16): used by
 * cldhash so its keystream - and therefore every digest - is identical in
 * every backend and every compile-time SIMD configuration (P1). */
CLDIFF_DEFINE_V2_FAST_FUNC(8, uint8_t, 7, 16, _fixed16)
CLDIFF_DEFINE_V2_FAST_FUNC(16, uint16_t, 15, 16, _fixed16)
CLDIFF_DEFINE_V2_FAST_FUNC(32, uint32_t, 31, 16, _fixed16)
CLDIFF_DEFINE_V2_FAST_FUNC(64, uint64_t, 63, 16, _fixed16)

#undef CLDIFF_DEFINE_V2_FAST_FUNC
#undef CLDIFF_DEFINE_FUNC
#undef CLDIFF_STEP
#undef CLDIFF_H_ALIGNED_V2
#undef CLDIFF_H_ROTL_C
#undef CLDIFF_H_ROTR_C
#undef CLDIFF_H_MUL
#undef CLDIFF_H_SIMD_LOOP
#undef CLDIFF_H_V2_ALIGN
#undef CLDIFF_H_V2_LANES
#undef CLDIFF_H_USE_SSE2
#undef CLDIFF_H_USE_AVX
#undef CLDIFF_H_USE_AVX512
#undef CLDIFF_H_UNLIKELY
#undef CLDIFF_H_CONSTEXPR
#undef CLDIFF_H_FORCEINLINE
#undef CLDIFF_H_RESTRICT
#undef CLDIFFRT_FN
#undef CLDIFFRT_FN_X
#undef CLDIFFRT_FN_V2
#undef CLDIFFRT_FN_V2_X
#undef CLDIFFRT_FN_V2_I
#undef CLDIFFRT_FN_I
