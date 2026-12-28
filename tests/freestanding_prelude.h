/*
 * CLDiffRT - freestanding prelude: the single source of truth for every
 * -ffreestanding -nostdinc build check.
 *
 * Purpose:
 *   The library headers include exactly three C headers - <stdint.h>,
 *   <stddef.h> and <stdbool.h> - all of which a freestanding C
 *   implementation is required to provide. A -nostdinc build removes every
 *   standard include directory (including the compiler's own freestanding
 *   copies), so this file supplies that minimal subset itself, together
 *   with the two compile-time allocator macros that cldhashrt.h requires in
 *   freestanding mode (P7: there is no default allocator without a hosted
 *   stdlib, by design).
 *
 *   The repository root therefore contains no <stdint.h>/<stddef.h>/
 *   <stdbool.h>/<cstdint>/<cstddef> of its own: nothing can shadow the OS's
 *   real headers when a consumer adds -I <cldiffrt> to its include path.
 *
 * Role in the cldiffrt test suite:
 *   Force-included (-include) by tests/freestanding_check.sh before every
 *   freestanding translation unit and header snippet. That script also
 *   materialises three one-line search stubs (<stdint.h>, <stddef.h>,
 *   <stdbool.h>) in a throw-away temp directory so the includes above
 *   resolve back to this file; all definitions live here, not in the stubs.
 *   Hosted builds never see this file.
 *
 * Requirements:
 *   - Any freestanding C11/C++17/C++20 compiler (GCC, Clang, MSVC);
 *     type widths come from the compiler's own __SIZEOF_*__ macros.
 *   - No libc, no assembly, no CPUID.
 *
 * Compatibility:
 *   - C11 and C++17/C++20 (guards and typedefs are valid in both).
 */

#ifndef CLDIFFRT_FREESTANDING_PRELUDE_H
#define CLDIFFRT_FREESTANDING_PRELUDE_H

/* ========================================================================= */
/* <stdint.h> subset: exact-width, least/fast, pointer and max-width types.  */
/* ========================================================================= */

#if defined(_MSC_VER)
typedef signed char        int8_t;
typedef unsigned char      uint8_t;
typedef signed short       int16_t;
typedef unsigned short     uint16_t;
typedef signed int         int32_t;
typedef unsigned int       uint32_t;
typedef signed long long   int64_t;
typedef unsigned long long uint64_t;
#else
/* Exact-width types straight from the compiler's own ABI macros: no
 * assumptions about char/short/int/long widths, no host dependency. */
#if defined(__INT8_TYPE__)
typedef __INT8_TYPE__   int8_t;
typedef __UINT8_TYPE__  uint8_t;
#endif
#if defined(__INT16_TYPE__)
typedef __INT16_TYPE__  int16_t;
typedef __UINT16_TYPE__ uint16_t;
#endif
#if defined(__INT32_TYPE__)
typedef __INT32_TYPE__  int32_t;
typedef __UINT32_TYPE__ uint32_t;
#endif
#if defined(__INT64_TYPE__)
typedef __INT64_TYPE__  int64_t;
typedef __UINT64_TYPE__ uint64_t;
#endif
#endif /* _MSC_VER */

typedef int8_t   int_least8_t;
typedef uint8_t  uint_least8_t;
typedef int8_t   int_fast8_t;
typedef uint8_t  uint_fast8_t;
typedef int16_t  int_least16_t;
typedef uint16_t uint_least16_t;
typedef int32_t  int_least32_t;
typedef uint32_t uint_least32_t;
typedef int64_t  int_least64_t;
typedef uint64_t uint_least64_t;

typedef int32_t  int_fast16_t;
typedef uint32_t uint_fast16_t;
typedef int32_t  int_fast32_t;
typedef uint32_t uint_fast32_t;
typedef int64_t  int_fast64_t;
typedef uint64_t uint_fast64_t;

typedef int64_t  intmax_t;
typedef uint64_t uintmax_t;

#if defined(_MSC_VER)
typedef long long          intptr_t;
typedef unsigned long long uintptr_t;
#elif defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 8
typedef long               intptr_t;
typedef unsigned long      uintptr_t;
#else
typedef int                intptr_t;
typedef unsigned int       uintptr_t;
#endif

#define INT8_MAX   127
#define INT8_MIN   (-128)
#define UINT8_MAX  255
#define INT16_MAX  32767
#define INT16_MIN  (-32768)
#define UINT16_MAX 65535
#define INT32_MAX  2147483647
#define INT32_MIN  (-2147483647 - 1)
#define UINT32_MAX 4294967295U
#define INT64_MAX  9223372036854775807LL
#define INT64_MIN  (-9223372036854775807LL - 1)
#define UINT64_MAX 18446744073709551615ULL
#define INTMAX_MAX  INT64_MAX
#define INTMAX_MIN  INT64_MIN
#define UINTMAX_MAX UINT64_MAX
#define INT8_C(v)   (v)
#define UINT8_C(v)  (v ## U)
#define INT16_C(v)  (v)
#define UINT16_C(v) (v ## U)
#define INT32_C(v)  (v)
#define UINT32_C(v) (v ## U)
#define INT64_C(v)  (v ## LL)
#define UINT64_C(v) (v ## ULL)
#define INTMAX_C(v)  (v ## LL)
#define UINTMAX_C(v) (v ## ULL)

/* ========================================================================= */
/* <stddef.h> subset: size_t / ptrdiff_t / NULL / offsetof / wchar_t.        */
/* ========================================================================= */

#if defined(_MSC_VER)
typedef unsigned long long size_t;
typedef long long          ptrdiff_t;
#else
typedef __SIZE_TYPE__    size_t;
typedef __PTRDIFF_TYPE__ ptrdiff_t;
#endif

#ifndef NULL
#ifdef __cplusplus
#define NULL 0
#else
#define NULL ((void*)0)
#endif
#endif

#ifndef offsetof
#define offsetof(TYPE, MEMBER) ((size_t)&(((TYPE*)0)->MEMBER))
#endif

#ifndef __cplusplus
#ifndef CLDIFFRT_FREESTANDING_WCHAR_T
#define CLDIFFRT_FREESTANDING_WCHAR_T
typedef int wchar_t;
#endif
#endif

#define SIZE_MAX    UINT64_MAX
#define PTRDIFF_MAX INT64_MAX
#define PTRDIFF_MIN INT64_MIN
#define INTPTR_MAX  INT64_MAX
#define INTPTR_MIN  INT64_MIN
#define UINTPTR_MAX UINT64_MAX

/* ========================================================================= */
/* <stdbool.h> subset: C++ already has a native bool.                        */
/* ========================================================================= */

#ifndef __cplusplus
#define bool _Bool
#define true 1
#define false 0
#endif
#define __bool_true_false_are_defined 1

/* ========================================================================= */
/* <stdalign.h> subset (C11 builds of the backends use alignas via the       */
/* library's own CLDHASHRT_H_ALIGN_* macros; _Alignas needs no header).      */
/* ========================================================================= */

/* ========================================================================= */
/* Allocator (P7): cldhashrt.h hard-errors in freestanding mode unless BOTH  */
/* macros are predefined. This deterministic in-BSS bump allocator keeps the */
/* freestanding units linkable and runnable without libc.                    */
/* ========================================================================= */

/* Arena size per translation unit. The largest single request in the hash
 * family is the stream batch buffer (BLOCK_SIZE * BATCH_BLOCKS * sizeof(TYPE)
 * = 4 MiB for u64), so 16 MiB leaves room for several streams at once. It is
 * plain BSS: pages are only committed as they are actually touched. */
#ifndef CLDIFFRT_FS_POOL_BYTES
#define CLDIFFRT_FS_POOL_BYTES (16u << 20)
#endif

static inline void* cldiffrt_fs_malloc(size_t n)
{
    /* Per-TU bump arena, never freed. */
    static unsigned char pool[CLDIFFRT_FS_POOL_BYTES];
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
#define CLDHASHRT_FREE_FN   cldiffrt_fs_free

#endif /* CLDIFFRT_FREESTANDING_PRELUDE_H */
