/*
 * CLDiffRT - Scalar backend (portable reference implementation).
 *
 * Purpose:
 *   Instantiates the byte-exact PRNG kernels of the original cldiff.h
 *   (v1 / cldiffv2 / cldiffv3 for u8/u16/u32/u64) as plain portable C,
 *   compiled with the BASE instruction set only. This unit is the default
 *   backend of the runtime dispatcher: it must run on any CPU without
 *   risking SIGILL, so it is built with -mno-sse2 on x86 (CMake) and
 *   caps the v2 lane width to 1 (CLDIFF_H_NOSIMD).
 *
 * Role in the cldiffrt architecture:
 *   Publishes cldiffrt_scalar_vt (see src/cldiffrt_internal.h) - the
 *   table the dispatcher points to until the OS/application explicitly
 *   selects a faster backend. The kernels themselves come from
 *   src/cldiffrt_backend_impl.inc, a verbatim copy of the reference
 *   formulas: scalar output is the golden stream all SIMD backends are
 *   compared against.
 *
 * Requirements:
 *   - C11 (or C++17/20), freestanding-safe (-ffreestanding -nostdinc).
 *   - NO inline assembly, NO <cpuid.h>/<intrin.h>, NO CPU probing:
 *     this file never asks which instructions the CPU supports.
 *
 * Compatibility:
 *   - C and C++ (extern "C" linkage inherited from cldiffrt.h).
 */

#include "cldiffrt.h"
#include "cldiffrt_internal.h"

/* Portable scalar: no SIMD lanes, 8-byte natural alignment for v2 state. */
#define CLDIFFRT_BACKEND scalar
#define CLDIFF_H_NOSIMD 1
#define CLDIFFRT_BACKEND_DEFINED 1
#include "cldiffrt_backend_impl.inc"

const cldiffrt_backend_vt cldiffrt_scalar_vt = {
    "scalar",
    0, /* not an alias */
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
