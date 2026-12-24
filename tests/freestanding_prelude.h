/*
 * CLDiffRT - freestanding allocator prelude.
 *
 * Purpose:
 *   Preincluded (-include) by tests/freestanding_check.sh before every
 *   freestanding translation unit and header snippet, because
 *   cldhashrt.h requires BOTH allocator macros (CLDHASHRT_MALLOC_FN /
 *   CLDHASHRT_FREE_FN) to be defined up front in freestanding builds -
 *   there is no default allocator without a hosted stdlib (P7, by
 *   design: the include hard-errors otherwise).
 *
 * Role in the cldiffrt test suite:
 *   Provides a deterministic in-BSS bump allocator so the freestanding
 *   units link and run without libc. Hosted builds never see this file.
 *
 * Requirements:
 *   - Freestanding headers from freestanding/ (stddef.h).
 *
 * Compatibility:
 *   - C11 and C++17/20 (the check compiles both).
 */

#ifndef CLDHASHRT_FREESTANDING_PRELUDE_H
#define CLDHASHRT_FREESTANDING_PRELUDE_H

#include <stddef.h>

static inline void* cldiffrt_fs_malloc(size_t n)
{
    /* Deterministic bump allocator: per-TU 1 MiB arena, never freed. */
    static unsigned char pool[1u << 20];
    static size_t used;
    void* p;

    if (n > (size_t)-1 - 16u)
        return (void*)0;
    if (used + n + 16u > sizeof pool)
        return (void*)0;
    p = pool + used;
    used += (n + 15u) & ~(size_t)15u;
    return p;
}

static inline void cldiffrt_fs_free(void* p)
{
    /* Bump arena: freeing is a no-op (all buffers live until exit). */
    (void)p;
}

#define CLDHASHRT_MALLOC_FN cldiffrt_fs_malloc
#define CLDHASHRT_FREE_FN cldiffrt_fs_free

#endif /* CLDHASHRT_FREESTANDING_PRELUDE_H */
