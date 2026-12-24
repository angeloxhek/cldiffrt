/*
 * CLDiffRT - Minimal freestanding <stddef.h> for -nostdinc builds.
 *
 * Purpose:
 *   Provides size_t / ptrdiff_t / NULL / offsetof so the cldiffrt library
 *   sources compile with -ffreestanding -nostdinc in OS kernels and other
 *   bare-metal environments without a hosted C library.
 *
 * Role in the cldiffrt architecture:
 *   Only used by the freestanding verification build; hosted builds pick
 *   up the toolchain's own <stddef.h>.
 *
 * Requirements:
 *   - Any freestanding C11/C++17/20 compiler (GCC, Clang, MSVC).
 *
 * Compatibility:
 *   - C and C++ (include guards compatible with both).
 */

#ifndef CLDIFFRT_FREESTANDING_STDDEF_H
#define CLDIFFRT_FREESTANDING_STDDEF_H

#if defined(_MSC_VER)
typedef unsigned long long size_t;
typedef long long          ptrdiff_t;
#elif defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 8
typedef unsigned long      size_t;
typedef long               ptrdiff_t;
#else
typedef unsigned int       size_t;
typedef int                ptrdiff_t;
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
#ifndef wchar_t
typedef int wchar_t;
#endif
#endif

#endif /* CLDIFFRT_FREESTANDING_STDDEF_H */
