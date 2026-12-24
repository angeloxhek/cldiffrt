/*
 * CLDiffRT - Runtime dispatcher for the PRNG backend selection.
 *
 * Purpose:
 *   Single place where the active SIMD backend is chosen and where the
 *   public PRNG entry points of cldiffrt.h (cldiff/cldiffv2/cldiffv3 for
 *   u8..u64, safe and _fast variants) are routed into the active backend
 *   table (cldiffrt_backend_vt from src/cldiffrt_internal.h).
 *
 * Role in the cldiffrt architecture:
 *   - Owns the process-wide backend state. Default state is
 *     CLDIFFRT_BACKEND_SCALAR, so before any explicit configuration from
 *     the OS or the host application the library runs the portable scalar
 *     kernels and can never raise SIGILL.
 *   - cldiffrt_set_backend() only stores a table pointer; it never
 *     executes backend code and never inspects the CPU (no CPUID, no
 *     inline assembly, no <cpuid.h>/<intrin.h>). The caller - the OS or
 *     the application - decides which instruction sets the machine has.
 *   - Safe wrappers (cldiff8, cldiffv2_64, ...) perform the original
 *     NULL-pointer checks here, once, and then call the backend's _fast
 *     kernel through the table.
 *   - cldiffv2_fast*_fixed16 routes the canonical 16-lane cldiffv2
 *     keystream generator (used by cldhash, upstream cldiff.h P1) into
 *     the same active table, so one backend switch accelerates it too.
 *
 * Requirements:
 *   - C11 (or C++17/20), freestanding-safe (-ffreestanding -nostdinc).
 *   - Link together with all backend units so every table is available.
 *
 * Compatibility:
 *   - C and C++ (all entry points are extern "C" via cldiffrt.h).
 */

#include "cldiffrt.h"
#include "cldiffrt_internal.h"

/*
 * Active backend table. Static initialization to the scalar table means
 * the very first generator call is always portable, regardless of what
 * the machine supports.
 */
static const cldiffrt_backend_vt* g_cldiffrt_active = &cldiffrt_scalar_vt;

static const cldiffrt_backend_vt* cldiffrt_vt_for(cldiffrt_backend_t backend)
{
    switch (backend) {
    case CLDIFFRT_BACKEND_SCALAR:
        return &cldiffrt_scalar_vt;
    case CLDIFFRT_BACKEND_SSE2:
        return &cldiffrt_sse2_vt;
    case CLDIFFRT_BACKEND_AVX2:
        return &cldiffrt_avx2_vt;
    case CLDIFFRT_BACKEND_AVX512:
        return &cldiffrt_avx512_vt;
    default:
        return (const cldiffrt_backend_vt*)0;
    }
}

int cldiffrt_backend_available(cldiffrt_backend_t backend)
{
    return cldiffrt_vt_for(backend) != (const cldiffrt_backend_vt*)0;
}

int cldiffrt_set_backend(cldiffrt_backend_t backend)
{
    const cldiffrt_backend_vt* vt = cldiffrt_vt_for(backend);
    if (!vt)
        return -1;
    g_cldiffrt_active = vt;
    return 0;
}

cldiffrt_backend_t cldiffrt_get_backend(void)
{
    if (g_cldiffrt_active == &cldiffrt_sse2_vt)
        return CLDIFFRT_BACKEND_SSE2;
    if (g_cldiffrt_active == &cldiffrt_avx2_vt)
        return CLDIFFRT_BACKEND_AVX2;
    if (g_cldiffrt_active == &cldiffrt_avx512_vt)
        return CLDIFFRT_BACKEND_AVX512;
    return CLDIFFRT_BACKEND_SCALAR;
}

const char* cldiffrt_backend_name(cldiffrt_backend_t backend)
{
    const cldiffrt_backend_vt* vt = cldiffrt_vt_for(backend);
    return vt ? vt->name : "unknown";
}

/* ------------------------------------------------------------------------- */
/* v1 - 2-word generator (safe wrappers + fast kernels).                     */
/* ------------------------------------------------------------------------- */

uint8_t cldiff_fast8(uint8_t* pp, uint8_t* gp)
{
    return g_cldiffrt_active->v1_u8(pp, gp);
}

uint16_t cldiff_fast16(uint16_t* pp, uint16_t* gp)
{
    return g_cldiffrt_active->v1_u16(pp, gp);
}

uint32_t cldiff_fast32(uint32_t* pp, uint32_t* gp)
{
    return g_cldiffrt_active->v1_u32(pp, gp);
}

uint64_t cldiff_fast64(uint64_t* pp, uint64_t* gp)
{
    return g_cldiffrt_active->v1_u64(pp, gp);
}

uint8_t cldiff8(uint8_t* pp, uint8_t* gp)
{
    if (CLDIFFRT_H_UNLIKELY((!pp) | (!gp))) return (uint8_t)0;
    return g_cldiffrt_active->v1_u8(pp, gp);
}

uint16_t cldiff16(uint16_t* pp, uint16_t* gp)
{
    if (CLDIFFRT_H_UNLIKELY((!pp) | (!gp))) return (uint16_t)0;
    return g_cldiffrt_active->v1_u16(pp, gp);
}

uint32_t cldiff32(uint32_t* pp, uint32_t* gp)
{
    if (CLDIFFRT_H_UNLIKELY((!pp) | (!gp))) return (uint32_t)0;
    return g_cldiffrt_active->v1_u32(pp, gp);
}

uint64_t cldiff64(uint64_t* pp, uint64_t* gp)
{
    if (CLDIFFRT_H_UNLIKELY((!pp) | (!gp))) return (uint64_t)0;
    return g_cldiffrt_active->v1_u64(pp, gp);
}

/* ------------------------------------------------------------------------- */
/* v2 - 512-element SIMD block generator (safe wrappers + fast kernels).     */
/* ------------------------------------------------------------------------- */

void cldiffv2_fast8(uint8_t* pp, uint8_t* gp, uint8_t* wp, uint8_t* xp,
                    uint8_t* out)
{
    g_cldiffrt_active->v2_u8(pp, gp, wp, xp, out);
}

void cldiffv2_fast16(uint16_t* pp, uint16_t* gp, uint16_t* wp, uint16_t* xp,
                     uint16_t* out)
{
    g_cldiffrt_active->v2_u16(pp, gp, wp, xp, out);
}

void cldiffv2_fast32(uint32_t* pp, uint32_t* gp, uint32_t* wp, uint32_t* xp,
                     uint32_t* out)
{
    g_cldiffrt_active->v2_u32(pp, gp, wp, xp, out);
}

void cldiffv2_fast64(uint64_t* pp, uint64_t* gp, uint64_t* wp, uint64_t* xp,
                     uint64_t* out)
{
    g_cldiffrt_active->v2_u64(pp, gp, wp, xp, out);
}

void cldiffv2_8(uint8_t* pp, uint8_t* gp, uint8_t* wp, uint8_t* xp,
                uint8_t* out)
{
    if (!pp || !gp || !wp || !xp || !out) return;
    g_cldiffrt_active->v2_u8(pp, gp, wp, xp, out);
}

void cldiffv2_16(uint16_t* pp, uint16_t* gp, uint16_t* wp, uint16_t* xp,
                 uint16_t* out)
{
    if (!pp || !gp || !wp || !xp || !out) return;
    g_cldiffrt_active->v2_u16(pp, gp, wp, xp, out);
}

void cldiffv2_32(uint32_t* pp, uint32_t* gp, uint32_t* wp, uint32_t* xp,
                 uint32_t* out)
{
    if (!pp || !gp || !wp || !xp || !out) return;
    g_cldiffrt_active->v2_u32(pp, gp, wp, xp, out);
}

void cldiffv2_64(uint64_t* pp, uint64_t* gp, uint64_t* wp, uint64_t* xp,
                 uint64_t* out)
{
    if (!pp || !gp || !wp || !xp || !out) return;
    g_cldiffrt_active->v2_u64(pp, gp, wp, xp, out);
}

/* ------------------------------------------------------------------------- */
/* v2 - fixed 16-lane canonical block generator (cldhash keystream, P1).      */
/* The algorithmic lane count is 16 in EVERY backend: the same math as the   */
/* reference 8-lane v2 above, only the feed-forward fold width differs.      */
/* ------------------------------------------------------------------------- */

void cldiffv2_fast8_fixed16(uint8_t* pp, uint8_t* gp, uint8_t* wp, uint8_t* xp,
                            uint8_t* out)
{
    g_cldiffrt_active->v2f16_u8(pp, gp, wp, xp, out);
}

void cldiffv2_fast16_fixed16(uint16_t* pp, uint16_t* gp, uint16_t* wp,
                             uint16_t* xp, uint16_t* out)
{
    g_cldiffrt_active->v2f16_u16(pp, gp, wp, xp, out);
}

void cldiffv2_fast32_fixed16(uint32_t* pp, uint32_t* gp, uint32_t* wp,
                             uint32_t* xp, uint32_t* out)
{
    g_cldiffrt_active->v2f16_u32(pp, gp, wp, xp, out);
}

void cldiffv2_fast64_fixed16(uint64_t* pp, uint64_t* gp, uint64_t* wp,
                             uint64_t* xp, uint64_t* out)
{
    g_cldiffrt_active->v2f16_u64(pp, gp, wp, xp, out);
}

/* ------------------------------------------------------------------------- */
/* v3 - 5-round deep-mixing generator (safe wrappers + fast kernels).        */
/* ------------------------------------------------------------------------- */

uint8_t cldiffv3_fast8(uint8_t* pp, uint8_t* gp, uint8_t* wp, uint8_t* xp)
{
    return g_cldiffrt_active->v3_u8(pp, gp, wp, xp);
}

uint16_t cldiffv3_fast16(uint16_t* pp, uint16_t* gp, uint16_t* wp, uint16_t* xp)
{
    return g_cldiffrt_active->v3_u16(pp, gp, wp, xp);
}

uint32_t cldiffv3_fast32(uint32_t* pp, uint32_t* gp, uint32_t* wp, uint32_t* xp)
{
    return g_cldiffrt_active->v3_u32(pp, gp, wp, xp);
}

uint64_t cldiffv3_fast64(uint64_t* pp, uint64_t* gp, uint64_t* wp, uint64_t* xp)
{
    return g_cldiffrt_active->v3_u64(pp, gp, wp, xp);
}

uint8_t cldiffv3_8(uint8_t* pp, uint8_t* gp, uint8_t* wp, uint8_t* xp)
{
    if (CLDIFFRT_H_UNLIKELY((!pp) | (!gp) | (!wp) | (!xp))) return (uint8_t)0;
    return g_cldiffrt_active->v3_u8(pp, gp, wp, xp);
}

uint16_t cldiffv3_16(uint16_t* pp, uint16_t* gp, uint16_t* wp, uint16_t* xp)
{
    if (CLDIFFRT_H_UNLIKELY((!pp) | (!gp) | (!wp) | (!xp))) return (uint16_t)0;
    return g_cldiffrt_active->v3_u16(pp, gp, wp, xp);
}

uint32_t cldiffv3_32(uint32_t* pp, uint32_t* gp, uint32_t* wp, uint32_t* xp)
{
    if (CLDIFFRT_H_UNLIKELY((!pp) | (!gp) | (!wp) | (!xp))) return (uint32_t)0;
    return g_cldiffrt_active->v3_u32(pp, gp, wp, xp);
}

uint64_t cldiffv3_64(uint64_t* pp, uint64_t* gp, uint64_t* wp, uint64_t* xp)
{
    if (CLDIFFRT_H_UNLIKELY((!pp) | (!gp) | (!wp) | (!xp))) return (uint64_t)0;
    return g_cldiffrt_active->v3_u64(pp, gp, wp, xp);
}
