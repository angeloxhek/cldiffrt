/*
 * CLDiffRT - cldhash block-layer backend: scalar.
 *
 * Purpose:
 *   Instantiates the byte-exact block layer of the single-header Constantless Difference cldhash.h
 *   (src/cldhashrt_backend_impl.inc: init/gen/crypt/compress/process for
 *   u8/u16/u32/u64) as the "scalar" backend. On x86 this unit is compiled
 *   with the dedicated instruction flags for scalar (see CMakeLists.txt); on
 *   non-x86 targets the SIMD variants compile as thin aliases over the
 *   scalar kernels (CLDIFFRT_SIMD_ALIAS).
 *
 * Role in the cldiffrt architecture:
 *   Publishes cldhashrt_scalar_vt (src/cldhashrt_internal.h); the dispatcher
 *   in src/cldhashrt_dispatch.c resolves it from the shared cldiffrt
 *   backend switch, so cldhash digests stay byte-identical across all
 *   backends while each build still gets its own ISA-tuned code.
 *
 * Requirements:
 *   - C11 (or C++17/20), freestanding-safe (-ffreestanding -nostdinc).
 *   - NO inline assembly, NO <cpuid.h>/<intrin.h>, NO CPU probing.
 *
 * Compatibility:
 *   - C and C++ (extern "C" linkage inherited from cldhashrt.h).
 */

#include "cldhashrt.h"
#include "cldhashrt_internal.h"

#define CLDHASHRT_BACKEND scalar
#define CLDHASHRT_BACKEND_DEFINED 1
#include "cldhashrt_backend_impl.inc"

const cldhash_backend_vt cldhashrt_scalar_vt = {
    "scalar",
    0,
    &cldhashrt_scalar_cldhash_init_block8,
    &cldhashrt_scalar_cldhash_gen_first_block8,
    &cldhashrt_scalar_cldhash_free_block8,
    &cldhashrt_scalar_cldhash_gen_next_block8,
    &cldhashrt_scalar_cldhash_crypt_block8,
    &cldhashrt_scalar_cldhash_compress_block8,
    &cldhashrt_scalar_cldhash_process_block8,
    &cldhashrt_scalar_cldhash_init_block16,
    &cldhashrt_scalar_cldhash_gen_first_block16,
    &cldhashrt_scalar_cldhash_free_block16,
    &cldhashrt_scalar_cldhash_gen_next_block16,
    &cldhashrt_scalar_cldhash_crypt_block16,
    &cldhashrt_scalar_cldhash_compress_block16,
    &cldhashrt_scalar_cldhash_process_block16,
    &cldhashrt_scalar_cldhash_init_block32,
    &cldhashrt_scalar_cldhash_gen_first_block32,
    &cldhashrt_scalar_cldhash_free_block32,
    &cldhashrt_scalar_cldhash_gen_next_block32,
    &cldhashrt_scalar_cldhash_crypt_block32,
    &cldhashrt_scalar_cldhash_compress_block32,
    &cldhashrt_scalar_cldhash_process_block32,
    &cldhashrt_scalar_cldhash_init_block64,
    &cldhashrt_scalar_cldhash_gen_first_block64,
    &cldhashrt_scalar_cldhash_free_block64,
    &cldhashrt_scalar_cldhash_gen_next_block64,
    &cldhashrt_scalar_cldhash_crypt_block64,
    &cldhashrt_scalar_cldhash_compress_block64,
    &cldhashrt_scalar_cldhash_process_block64
};
