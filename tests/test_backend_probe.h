/*
 * CLDiffRT test helper - CPU capability probe shared by the test binaries.
 *
 * Purpose:
 *   The library never probes the processor (no CPUID, no <cpuid.h>, no
 *   <intrin.h>, no assembly): the OS/application decides which backend to
 *   activate. The test suite therefore has to answer "can this machine
 *   execute backend X?" itself - this header is that answer, kept in ONE
 *   place and shared by tests/cldiff_backend_equiv_test.cpp and
 *   tests/cldhashrt_bench.cpp.
 *
 * Role in the cldiffrt test suite:
 *   Test-only helper. It is never compiled into the library and is never
 *   installed; the library keeps zero knowledge of the host CPU.
 *
 * Requirements:
 *   - C++17. x86 builds use the compiler's __get_cpuid builtins; on other
 *     architectures the SIMD units are scalar aliases, so every backend is
 *     reported as available.
 *
 * Compatibility:
 *   - No assembly. Windows: <intrin.h>. Elsewhere: <cpuid.h>.
 */

#ifndef CLDIFFRT_TEST_BACKEND_PROBE_H
#define CLDIFFRT_TEST_BACKEND_PROBE_H

#include "cldiffrt.h"

#if defined(_WIN32)
#include <intrin.h>
#elif defined(__i386__) || defined(__x86_64__)
#include <cpuid.h>
#endif

/* SSE2 - guaranteed by the x86-64 ABI, probed on 32-bit x86. */
static inline bool cldiffrt_test_cpu_has_sse2()
{
#if defined(__x86_64__) || defined(_M_X64)
    return true;
#elif defined(__i386__) || defined(_M_IX86)
    unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
    if (!__get_cpuid(1, &eax, &ebx, &ecx, &edx)) return false;
    return (edx & (1u << 26)) != 0; /* EDX.SSE2 */
#else
    return false;
#endif
}

/* AVX2 - CPUID.7:EBX.AVX2 plus OS support for XSAVE/YMM state. */
static inline bool cldiffrt_test_cpu_has_avx2()
{
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#if defined(_MSC_VER)
    int info[4] = { 0 };
    __cpuid(info, 7);
    const unsigned int ebx = (unsigned int)info[1];
    int info1[4] = { 0 };
    __cpuid(info1, 1);
    const unsigned int ecx1 = (unsigned int)info1[2];
    const bool osxsave = (ecx1 & (1u << 27)) != 0;
    const bool ymm = (ecx1 & (1u << 28)) != 0;
    if (!osxsave || !ymm) return false;
    return (ebx & (1u << 5)) != 0;
#else
    unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
    if (!__get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx)) return false;
    const bool avx2 = (ebx & (1u << 5)) != 0;
    unsigned int eax1 = 0, ebx1 = 0, ecx1 = 0, edx1 = 0;
    if (!__get_cpuid(1, &eax1, &ebx1, &ecx1, &edx1)) return false;
    const bool osxsave = (ecx1 & (1u << 27)) != 0;
    const bool avx = (ecx1 & (1u << 28)) != 0;
    return osxsave && avx && avx2;
#endif
#else
    return false;
#endif
}

/* AVX-512 - AVX512F + AVX512DQ + AVX512BW + AVX512VL and OS ZMM state. */
static inline bool cldiffrt_test_cpu_has_avx512()
{
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#if defined(_MSC_VER)
    int info[4] = { 0 };
    __cpuid(info, 7);
    const unsigned int ebx = (unsigned int)info[1];
    int info1[4] = { 0 };
    __cpuid(info1, 1);
    if (((unsigned int)info1[2] & (1u << 27)) == 0) return false; /* OSXSAVE */
    const unsigned int need = (1u << 16) | (1u << 17) | (1u << 30) | (1u << 31);
    return (ebx & need) == need;
#else
    unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
    if (!__get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx)) return false;
    const unsigned int need = (1u << 16) | (1u << 17) | (1u << 30) | (1u << 31);
    if ((ebx & need) != need) return false;
    unsigned int eax1 = 0, ebx1 = 0, ecx1 = 0, edx1 = 0;
    if (!__get_cpuid(1, &eax1, &ebx1, &ecx1, &edx1)) return false;
    return (ecx1 & (1u << 27)) != 0; /* OSXSAVE */
#endif
#else
    return false;
#endif
}

/* Can this CPU execute the instructions of the given backend? */
static inline bool cldiffrt_test_backend_supported_by_cpu(cldiffrt_backend_t be)
{
    switch (be) {
    case CLDIFFRT_BACKEND_SCALAR: return true;
    case CLDIFFRT_BACKEND_SSE2:   return cldiffrt_test_cpu_has_sse2();
    case CLDIFFRT_BACKEND_AVX2:   return cldiffrt_test_cpu_has_avx2();
    case CLDIFFRT_BACKEND_AVX512: return cldiffrt_test_cpu_has_avx512();
    default:                      return false;
    }
}

/* Is the backend both built into the library and executable here? */
static inline bool cldiffrt_test_backend_usable(cldiffrt_backend_t be)
{
    return cldiffrt_backend_available(be) != 0 &&
        cldiffrt_test_backend_supported_by_cpu(be);
}

#endif /* CLDIFFRT_TEST_BACKEND_PROBE_H */
