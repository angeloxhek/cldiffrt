/*
 * CLDiffRT - Runtime dispatcher for the cldhash block layer.
 *
 * Purpose:
 *   Implements the public block-layer entry points declared in
 *   cldhashrt.h (cldhash_init_block8 ... cldhash_process_block64) by
 *   routing them into the active cldhash_backend_vt, and provides the
 *   cldhashrt_set_backend/cldhashrt_get_backend/cldhashrt_backend_name
 *   convenience API (a thin alias over the single cldiffrt switch).
 *
 * Role in the cldiffrt architecture:
 *   - The active backend index is owned by cldiffrt_dispatch.c; this
 *     unit resolves it through cldiffrt_get_backend() on each dispatch,
 *     so cldiff and cldhash can never drift apart - one switch drives
 *     both families.
 *   - Until the OS/application explicitly selects a faster backend the
 *     switch reads CLDIFFRT_BACKEND_SCALAR, so a cold start can never
 *     raise SIGILL (no CPUID, no inline assembly, no <cpuid.h>).
 *   - Also owns the single definition of the cldhash allocator hooks
 *     (cldhash_g_malloc / cldhash_g_free) shared by all translation
 *     units.
 *
 * Requirements:
 *   - C11 (or C++17/20), freestanding-safe (-ffreestanding -nostdinc).
 *   - Link together with all cldhash backend units and cldiffrt_dispatch.
 *
 * Compatibility:
 *   - C and C++ (all entry points are extern "C" via cldhashrt.h).
 */

#include "cldhashrt.h"
#include "cldhashrt_internal.h"
#include "cldiffrt.h"

/* Single process-wide allocator hooks (declared extern in cldhashrt.h). */
cldhash_malloc_func_t cldhash_g_malloc = 0;
cldhash_free_func_t cldhash_g_free = 0;

void cldhash_set_allocators(
    cldhash_malloc_func_t malloc_func,
    cldhash_free_func_t free_func)
{
    cldhash_g_malloc = malloc_func;
    cldhash_g_free = free_func;
}

/* Resolve the active table from the shared cldiffrt backend switch. */
static const cldhash_backend_vt* cldhash_vt_active(void)
{
    switch (cldiffrt_get_backend()) {
    case CLDIFFRT_BACKEND_SSE2:
        return &cldhashrt_sse2_vt;
    case CLDIFFRT_BACKEND_AVX2:
        return &cldhashrt_avx2_vt;
    case CLDIFFRT_BACKEND_AVX512:
        return &cldhashrt_avx512_vt;
    case CLDIFFRT_BACKEND_SCALAR:
    default:
        return &cldhashrt_scalar_vt;
    }
}

/* ------------------------------------------------------------------------- */
/* Backend selection API (alias of the single cldiffrt switch).             */
/* ------------------------------------------------------------------------- */

int cldhashrt_set_backend(cldiffrt_backend_t backend)
{
    return cldiffrt_set_backend(backend);
}

cldiffrt_backend_t cldhashrt_get_backend(void)
{
    return cldiffrt_get_backend();
}

const char* cldhashrt_backend_name(cldiffrt_backend_t backend)
{
    return cldiffrt_backend_name(backend);
}

int cldhashrt_backend_available(cldiffrt_backend_t backend)
{
    return cldiffrt_backend_available(backend);
}

/* ------------------------------------------------------------------------- */
/* Block layer entry points (u8).                                            */
/* ------------------------------------------------------------------------- */

bool cldhash_init_block8(CLDHashBlock8* blk, size_t n, size_t block_index,
                         size_t layer, size_t pad_bytes)
{
    return cldhash_vt_active()->init_block8(blk, n, block_index, layer,
                                            pad_bytes);
}

CLDHashBlock8* cldhash_gen_first_block8(void)
{
    return cldhash_vt_active()->gen_first_block8();
}

void cldhash_free_block8(CLDHashBlock8* blk)
{
    cldhash_vt_active()->free_block8(blk);
}

bool cldhash_gen_next_block8(CLDHashBlock8* prev, const uint8_t* block,
                             size_t n)
{
    return cldhash_vt_active()->gen_next_block8(prev, block, n);
}

bool cldhash_crypt_block8(CLDHashBlock8* blk, const uint8_t* src, size_t n)
{
    return cldhash_vt_active()->crypt_block8(blk, src, n);
}

bool cldhash_compress_block8(const CLDHashBlock8* blk,
                             CLDHashBlockResult8 out)
{
    return cldhash_vt_active()->compress_block8(blk, out);
}

bool cldhash_process_block8(CLDHashBlock8* blk, const uint8_t* src, size_t n,
                            CLDHashBlockResult8 out)
{
    return cldhash_vt_active()->process_block8(blk, src, n, out);
}

/* ------------------------------------------------------------------------- */
/* Block layer entry points (u16).                                           */
/* ------------------------------------------------------------------------- */

bool cldhash_init_block16(CLDHashBlock16* blk, size_t n, size_t block_index,
                          size_t layer, size_t pad_bytes)
{
    return cldhash_vt_active()->init_block16(blk, n, block_index, layer,
                                             pad_bytes);
}

CLDHashBlock16* cldhash_gen_first_block16(void)
{
    return cldhash_vt_active()->gen_first_block16();
}

void cldhash_free_block16(CLDHashBlock16* blk)
{
    cldhash_vt_active()->free_block16(blk);
}

bool cldhash_gen_next_block16(CLDHashBlock16* prev, const uint16_t* block,
                              size_t n)
{
    return cldhash_vt_active()->gen_next_block16(prev, block, n);
}

bool cldhash_crypt_block16(CLDHashBlock16* blk, const uint16_t* src, size_t n)
{
    return cldhash_vt_active()->crypt_block16(blk, src, n);
}

bool cldhash_compress_block16(const CLDHashBlock16* blk,
                              CLDHashBlockResult16 out)
{
    return cldhash_vt_active()->compress_block16(blk, out);
}

bool cldhash_process_block16(CLDHashBlock16* blk, const uint16_t* src,
                             size_t n, CLDHashBlockResult16 out)
{
    return cldhash_vt_active()->process_block16(blk, src, n, out);
}

/* ------------------------------------------------------------------------- */
/* Block layer entry points (u32).                                           */
/* ------------------------------------------------------------------------- */

bool cldhash_init_block32(CLDHashBlock32* blk, size_t n, size_t block_index,
                          size_t layer, size_t pad_bytes)
{
    return cldhash_vt_active()->init_block32(blk, n, block_index, layer,
                                             pad_bytes);
}

CLDHashBlock32* cldhash_gen_first_block32(void)
{
    return cldhash_vt_active()->gen_first_block32();
}

void cldhash_free_block32(CLDHashBlock32* blk)
{
    cldhash_vt_active()->free_block32(blk);
}

bool cldhash_gen_next_block32(CLDHashBlock32* prev, const uint32_t* block,
                              size_t n)
{
    return cldhash_vt_active()->gen_next_block32(prev, block, n);
}

bool cldhash_crypt_block32(CLDHashBlock32* blk, const uint32_t* src, size_t n)
{
    return cldhash_vt_active()->crypt_block32(blk, src, n);
}

bool cldhash_compress_block32(const CLDHashBlock32* blk,
                              CLDHashBlockResult32 out)
{
    return cldhash_vt_active()->compress_block32(blk, out);
}

bool cldhash_process_block32(CLDHashBlock32* blk, const uint32_t* src,
                             size_t n, CLDHashBlockResult32 out)
{
    return cldhash_vt_active()->process_block32(blk, src, n, out);
}

/* ------------------------------------------------------------------------- */
/* Block layer entry points (u64).                                           */
/* ------------------------------------------------------------------------- */

bool cldhash_init_block64(CLDHashBlock64* blk, size_t n, size_t block_index,
                          size_t layer, size_t pad_bytes)
{
    return cldhash_vt_active()->init_block64(blk, n, block_index, layer,
                                             pad_bytes);
}

CLDHashBlock64* cldhash_gen_first_block64(void)
{
    return cldhash_vt_active()->gen_first_block64();
}

void cldhash_free_block64(CLDHashBlock64* blk)
{
    cldhash_vt_active()->free_block64(blk);
}

bool cldhash_gen_next_block64(CLDHashBlock64* prev, const uint64_t* block,
                              size_t n)
{
    return cldhash_vt_active()->gen_next_block64(prev, block, n);
}

bool cldhash_crypt_block64(CLDHashBlock64* blk, const uint64_t* src, size_t n)
{
    return cldhash_vt_active()->crypt_block64(blk, src, n);
}

bool cldhash_compress_block64(const CLDHashBlock64* blk,
                              CLDHashBlockResult64 out)
{
    return cldhash_vt_active()->compress_block64(blk, out);
}

bool cldhash_process_block64(CLDHashBlock64* blk, const uint64_t* src,
                             size_t n, CLDHashBlockResult64 out)
{
    return cldhash_vt_active()->process_block64(blk, src, n, out);
}
