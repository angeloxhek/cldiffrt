/*
 * CLDiffRT - AVX2 backend (x86/x64 SIMD lane width 8).
 *
 * Purpose:
 *   Instantiates the byte-exact PRNG kernels of the original cldiff.h
 *   compiled with -mavx2 (GCC/Clang) or /arch:AVX2 (MSVC), so the v2
 *   block generator runs 8 lanes wide while v1/v3 remain bit-identical
 *   to the scalar reference. On non-x86 targets this unit compiles as a
 *   thin alias over the scalar kernels (CLDIFFRT_SIMD_ALIAS).
 *
 * Role in the cldiffrt architecture:
 *   Publishes cldiffrt_avx2_vt; selected only through an explicit
 *   cldiffrt_set_backend(CLDIFFRT_BACKEND_AVX2) call from the OS or the
 *   host application - the library itself never probes the CPU.
 *
 * Requirements:
 *   - x86/x64 with AVX2 when selected at runtime, or alias build.
 *   - C11 (or C++17/20), freestanding-safe (-ffreestanding -nostdinc).
 *   - NO inline assembly, NO <cpuid.h>/<intrin.h>.
 *
 * Compatibility:
 *   - C and C++ (extern "C" linkage inherited from cldiffrt.h).
 */

#include "cldiffrt.h"
#include "cldiffrt_internal.h"

#if defined(CLDIFFRT_SIMD_ALIAS)

/* Non-x86: expose the scalar kernels under the avx2 table. */
const cldiffrt_backend_vt cldiffrt_avx2_vt = {
    "avx2",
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

#else /* native AVX2 build */

/*
 * AVX2: the original lane selection falls through to 8 lanes (32-byte
 * alignment) whenever no AVX512 feature macro is visible - exactly what
 * -mavx2 produces.
 */
#define CLDIFFRT_BACKEND avx2
#define CLDIFFRT_BACKEND_DEFINED 1
#include "cldiffrt_backend_impl.inc"

const cldiffrt_backend_vt cldiffrt_avx2_vt = {
    "avx2",
    0, /* not an alias */
    &cldiffrt_avx2_cldiff_fast8,
    &cldiffrt_avx2_cldiff_fast16,
    &cldiffrt_avx2_cldiff_fast32,
    &cldiffrt_avx2_cldiff_fast64,
    &cldiffrt_avx2_cldiffv2_fast8,
    &cldiffrt_avx2_cldiffv2_fast16,
    &cldiffrt_avx2_cldiffv2_fast32,
    &cldiffrt_avx2_cldiffv2_fast64,
    &cldiffrt_avx2_cldiffv3_fast8,
    &cldiffrt_avx2_cldiffv3_fast16,
    &cldiffrt_avx2_cldiffv3_fast32,
    &cldiffrt_avx2_cldiffv3_fast64,
    &cldiffrt_avx2_cldiffv2_fast8_fixed16,
    &cldiffrt_avx2_cldiffv2_fast16_fixed16,
    &cldiffrt_avx2_cldiffv2_fast32_fixed16,
    &cldiffrt_avx2_cldiffv2_fast64_fixed16
};

#endif /* CLDIFFRT_SIMD_ALIAS */
