/*
 * CLDiffRT - Minimal freestanding <stdint.h> for -nostdinc builds.
 *
 * Purpose:
 *   Provides the exact subset of fixed-width integer types that the
 *   cldiffrt library sources use, so the whole library can be compiled
 *   with -ffreestanding -nostdinc (OS kernels, bootloaders, bare metal)
 *   where the toolchain's or OS's standard headers are unavailable.
 *
 * Role in the cldiffrt architecture:
 *   Only used by the freestanding verification build (tests are compiled
 *   with the normal system headers); hosted builds never see this file.
 *
 * Requirements:
 *   - Any freestanding C11/C++17/20 compiler (GCC, Clang, MSVC); type
 *     widths are derived from the compiler's __SIZEOF_*__ macros.
 *   - No libc, no assembly, no CPUID.
 *
 * Compatibility:
 *   - C and C++ (include guards compatible with both).
 */

#ifndef CLDIFFRT_FREESTANDING_STDINT_H
#define CLDIFFRT_FREESTANDING_STDINT_H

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
#if defined(__CHAR_BIT__) && __CHAR_BIT__ == 8
typedef signed char        int8_t;
typedef unsigned char      uint8_t;
#endif
#if defined(__SIZEOF_SHORT__) && __SIZEOF_SHORT__ == 2
typedef signed short       int16_t;
typedef unsigned short     uint16_t;
#endif
#if defined(__SIZEOF_INT__) && __SIZEOF_INT__ == 4
typedef signed int         int32_t;
typedef unsigned int       uint32_t;
#endif
#if defined(__SIZEOF_LONG__) && __SIZEOF_LONG__ == 8
typedef signed long        int64_t;
typedef unsigned long      uint64_t;
#elif defined(__SIZEOF_LONG_LONG__) && __SIZEOF_LONG_LONG__ == 8
typedef signed long long   int64_t;
typedef unsigned long long uint64_t;
#endif
#endif /* _MSC_VER */

/* Exact-width types (all supported targets provide them here). */
typedef int8_t   int_least8_t;
typedef uint8_t  uint_least8_t;
typedef int16_t  int_least16_t;
typedef uint16_t uint_least16_t;
typedef int32_t  int_least32_t;
typedef uint32_t uint_least32_t;
typedef int64_t  int_least64_t;
typedef uint64_t uint_least64_t;

typedef int8_t   int_fast8_t;
typedef uint8_t  uint_fast8_t;
typedef int32_t  int_fast16_t;
typedef uint32_t uint_fast16_t;
typedef int32_t  int_fast32_t;
typedef uint32_t uint_fast32_t;
typedef int64_t  int_fast64_t;
typedef uint64_t uint_fast64_t;

typedef int64_t  intmax_t;
typedef uint64_t uintmax_t;

/* Pointer-width integer types. */
#if defined(_MSC_VER)
typedef unsigned long long uintptr_t;
typedef long long          intptr_t;
#elif defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 8
typedef unsigned long      uintptr_t;
typedef long               intptr_t;
#else
typedef unsigned int       uintptr_t;
typedef int                intptr_t;
#endif

/* Limit macros. */
#define INT8_MIN   (-128)
#define INT8_MAX   127
#define UINT8_MAX  255
#define INT16_MIN  (-32768)
#define INT16_MAX  32767
#define UINT16_MAX 65535
#define INT32_MIN  (-2147483647 - 1)
#define INT32_MAX  2147483647
#define UINT32_MAX 4294967295U
#define INT64_MIN  (-9223372036854775807LL - 1)
#define INT64_MAX  9223372036854775807LL
#define UINT64_MAX 18446744073709551615ULL
#define INTMAX_MIN INT64_MIN
#define INTMAX_MAX INT64_MAX
#define UINTMAX_MAX UINT64_MAX
#define SIZE_MAX UINT64_MAX
#define INTPTR_MIN INT64_MIN
#define INTPTR_MAX INT64_MAX
#define UINTPTR_MAX UINT64_MAX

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

#endif /* CLDIFFRT_FREESTANDING_STDINT_H */
