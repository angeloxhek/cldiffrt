/*
 * CLDiffRT - SSE2 backend (x86/x64 SIMD lane width 4).
 *
 * Purpose:
 *   Instantiates the byte-exact PRNG kernels of the original cldiff.h
 *   compiled with -msse2 (GCC/Clang) or the default x64 codegen (MSVC),
 *   so the v2 block generator runs 4 lanes wide while v1/v3 stay
 *   bit-identical to the scalar reference. On non-x86 targets this unit
 *   compiles as a thin alias over the scalar kernels (CLDIFFRT_SIMD_ALIAS).
 *
 * Role in the cldiffrt architecture:
 *   Publishes cldiffrt_sse2_vt; selected only through an explicit
 *   cldiffrt_set_backend(CLDIFFRT_BACKEND_SSE2) call from the OS or the
 *   host application - the library itself never probes the CPU.
 *
 * Requirements:
 *   - x86/x64 with SSE2 (always present on x86-64), or alias build.
 *   - C11 (or C++17/20), freestanding-safe (-ffreestanding -nostdinc).
 *   - NO inline assembly, NO <cpuid.h>/<intrin.h>.
 *
 * Compatibility:
 *   - C and C++ (extern "C" linkage inherited from cldiffrt.h).
 */

#include "cldiffrt.h"
#include "cldiffrt_internal.h"

#if defined(CLDIFFRT_SIMD_ALIAS)

/* Non-x86: expose the scalar kernels under the sse2 table. */
const cldiffrt_backend_vt cldiffrt_sse2_vt = {
    "sse2",
    1, /* alias over scalar */
    &cldiffrt_scalar_cldiff_fast8,
    &cldiffrt_scalar_cldiff_fast16,
    &cldiffrt_scalar_cldiff_fast32,
    &cldiffrt_scalar_cldiff_fast64,
    &cldiffrt_scalar_cldiffv2_fast8,
    &cldiffrt_scalar_cldiffv2_fast16,
    &cldiffrt_scalar_cldiffv2_fast32,
    &cldiffrt_scalar_cldiffv2_fast64,
    &cldiffrt_scalar_cldiffv3_fast8,
    &cldiffrt_scalar_cldiffv3_fast16,
    &cldiffrt_scalar_cldiffv3_fast32,
    &cldiffrt_scalar_cldiffv3_fast64,
    &cldiffrt_scalar_cldiffv2_fast8_fixed16,
    &cldiffrt_scalar_cldiffv2_fast16_fixed16,
    &cldiffrt_scalar_cldiffv2_fast32_fixed16,
    &cldiffrt_scalar_cldiffv2_fast64_fixed16
};

#else /* native SSE2 build */

/* SSE2 only: cap the v2 lane width at 4 x 32-bit lanes (original NOAVX). */
#define CLDIFFRT_BACKEND sse2
#define CLDIFF_H_NOAVX 1
#define CLDIFFRT_BACKEND_DEFINED 1
#include "cldiffrt_backend_impl.inc"

const cldiffrt_backend_vt cldiffrt_sse2_vt = {
    "sse2",
    0, /* not an alias */
    &cldiffrt_sse2_cldiff_fast8,
    &cldiffrt_sse2_cldiff_fast16,
    &cldiffrt_sse2_cldiff_fast32,
    &cldiffrt_sse2_cldiff_fast64,
    &cldiffrt_sse2_cldiffv2_fast8,
    &cldiffrt_sse2_cldiffv2_fast16,
    &cldiffrt_sse2_cldiffv2_fast32,
    &cldiffrt_sse2_cldiffv2_fast64,
    &cldiffrt_sse2_cldiffv3_fast8,
    &cldiffrt_sse2_cldiffv3_fast16,
    &cldiffrt_sse2_cldiffv3_fast32,
    &cldiffrt_sse2_cldiffv3_fast64,
    &cldiffrt_sse2_cldiffv2_fast8_fixed16,
    &cldiffrt_sse2_cldiffv2_fast16_fixed16,
    &cldiffrt_sse2_cldiffv2_fast32_fixed16,
    &cldiffrt_sse2_cldiffv2_fast64_fixed16
};

#endif /* CLDIFFRT_SIMD_ALIAS */
