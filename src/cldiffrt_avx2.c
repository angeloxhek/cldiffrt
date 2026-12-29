/*
 * CLDiffRT - AVX2 backend (256-bit vectors, 4x uint64_t per register).
 *
 * Purpose:
 *   Instantiates the byte-exact PRNG kernels of the Constantless Difference
 *   cldiff family compiled with -mavx2 (GCC/Clang) or /arch:AVX2 (MSVC).
 *   The v2 lane loop keeps its fixed 16 algorithm lanes and is vectorized
 *   four words at a time; v1/v3 remain bit-identical to the scalar
 *   reference. On non-x86 targets this unit compiles as a thin alias over
 *   the scalar kernels (CLDIFFRT_SIMD_ALIAS).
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
    &cldiffrt_scalar_cldiffv3_fast64
};

#else /* native AVX2 build */

/*
 * AVX2: the lane arrays keep their fixed 16 algorithm lanes (32-byte
 * alignment) and the compiler vectorizes them with 256-bit registers -
 * exactly what -mavx2 produces.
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
    &cldiffrt_avx2_cldiffv3_fast64
};

#endif /* CLDIFFRT_SIMD_ALIAS */
