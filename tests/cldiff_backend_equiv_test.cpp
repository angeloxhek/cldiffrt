/*
 * CLDiffRT test - Runtime backend equivalence & throughput suite.
 *
 * Purpose:
 *   The mandatory runtime-dispatch test required by the cldiffrt design:
 *   inside ONE process run it force-switches the dispatcher through
 *   SCALAR -> SSE2 -> AVX2 -> AVX512 (skipping backends this CPU cannot
 *   execute, detected OUTSIDE the library via __builtin_cpu_supports /
 *   IsProcessorFeaturePresent - the library itself never probes the CPU),
 *   and verifies that every activated backend produces byte-identical
 *   cldiff v1/v2/v3 streams for ALL word widths (u8/u16/u32/u64) and
 *   byte-identical cldhashrt digests (raw hash + stream hash) for all
 *   widths. Finally it measures the runtime speed of each backend and
 *   prints a summary table.
 *
 * Role in the cldiffrt test suite:
 *   Guards the core promise of the project: 100% bit-compatibility of
 *   every SIMD backend with the scalar reference (which itself matches
 *   the original cldiff/cldhash test vectors), plus visibility into the
 *   per-backend throughput the OS/application can unlock at runtime.
 *
 * Requirements:
 *   - C++17, links against the cldiffrt/cldhashrt library units.
 *   - On x86: CPU feature detection is done here (test code), never in
 *     the library. On non-x86 the SIMD units are scalar aliases, so all
 *     four backend selections are expected to be available.
 *
 * Compatibility:
 *   - C++ only; no assembly in the test either (compilers' builtins).
 */

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <chrono>

#ifdef _WIN32
#include <intrin.h>
#else
#include <cpuid.h>
#endif

#include "cldiffrt.h"
#include "cldhashrt.h"

/* ------------------------------------------------------------------------- */
/* CPU capability detection - lives in the TEST, never in the library.       */
/* ------------------------------------------------------------------------- */

static bool cpu_has_sse2() {
#if defined(__x86_64__) || defined(_M_X64)
    return true; /* guaranteed on x86-64 */
#elif defined(__i386__) || defined(_M_IX86)
    unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
    if (!__get_cpuid(1, &eax, &ebx, &ecx, &edx)) return false;
    return (edx & (1u << 26)) != 0;
#else
    return false;
#endif
}

static bool cpu_has_avx2() {
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#  if defined(_MSC_VER)
    int info[4] = {};
    __cpuid(info, 7);
    unsigned int ebx = static_cast<unsigned int>(info[1]);
    unsigned int ecx = static_cast<unsigned int>(info[2]);
    int info1[4] = {};
    __cpuid(info1, 1);
    unsigned int osxsave = (static_cast<unsigned int>(info1[2]) & (1u << 27)) != 0;
    unsigned int ymm = (static_cast<unsigned int>(info1[2]) & (1u << 28)) != 0;
    if (!osxsave || !ymm) return false;
    return (ebx & (1u << 5)) != 0;
#  else
    unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
    if (!__get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx)) return false;
    unsigned int fma_avx2 = (ebx & (1u << 5)) != 0;
    unsigned int eax1 = 0, ebx1 = 0, ecx1 = 0, edx1 = 0;
    if (!__get_cpuid(1, &eax1, &ebx1, &ecx1, &edx1)) return false;
    bool osxsave = (ecx1 & (1u << 27)) != 0;
    bool avx = (ecx1 & (1u << 28)) != 0;
    return osxsave && avx && fma_avx2;
#  endif
#else
    return false;
#endif
}

static bool cpu_has_avx512() {
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#  if defined(_MSC_VER)
    int info[4] = {};
    __cpuid(info, 7);
    unsigned int ebx = static_cast<unsigned int>(info[1]);
    int info1[4] = {};
    __cpuid(info1, 1);
    unsigned int osxsave = (static_cast<unsigned int>(info1[2]) & (1u << 27)) != 0;
    if (!osxsave) return false;
    /* AVX512F (bit 16) + AVX512BW (30) + AVX512VL (31) + AVX512DQ (17). */
    unsigned int need = (1u << 16) | (1u << 17) | (1u << 30) | (1u << 31);
    return (ebx & need) == need;
#  else
    unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
    if (!__get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx)) return false;
    unsigned int need = (1u << 16) | (1u << 17) | (1u << 30) | (1u << 31);
    if ((ebx & need) != need) return false;
    unsigned int eax1 = 0, ebx1 = 0, ecx1 = 0, edx1 = 0;
    if (!__get_cpuid(1, &eax1, &ebx1, &ecx1, &edx1)) return false;
    return (ecx1 & (1u << 27)) != 0; /* OSXSAVE */
#  endif
#else
    return false;
#endif
}

static bool backend_supported_by_cpu(cldiffrt_backend_t be) {
    switch (be) {
    case CLDIFFRT_BACKEND_SCALAR: return true;
    case CLDIFFRT_BACKEND_SSE2:   return cpu_has_sse2();
    case CLDIFFRT_BACKEND_AVX2:   return cpu_has_avx2();
    case CLDIFFRT_BACKEND_AVX512: return cpu_has_avx512();
    default: return false;
    }
}

/* ------------------------------------------------------------------------- */
/* Reference (scalar) snapshots                                               */
/* ------------------------------------------------------------------------- */

struct Snapshot {
    /* v1/v3 per-width streams */
    uint8_t  v1_u8[256],  v3_u8[256];
    uint16_t v1_u16[256], v3_u16[256];
    uint32_t v1_u32[256], v3_u32[256];
    uint64_t v1_u64[256], v3_u64[256];
    /* v2 blocks per width (512 elements each) */
    uint8_t  v2_u8[CLDIFFRT_V2_BLOCK_SIZE];
    uint16_t v2_u16[CLDIFFRT_V2_BLOCK_SIZE];
    uint32_t v2_u32[CLDIFFRT_V2_BLOCK_SIZE];
    uint64_t v2_u64[CLDIFFRT_V2_BLOCK_SIZE];
    /* cldiffv2 canonical fixed16 keystreams per width (P1) */
    uint8_t  v2f16_u8[CLDIFFRT_V2_BLOCK_SIZE];
    uint16_t v2f16_u16[CLDIFFRT_V2_BLOCK_SIZE];
    uint32_t v2f16_u32[CLDIFFRT_V2_BLOCK_SIZE];
    uint64_t v2f16_u64[CLDIFFRT_V2_BLOCK_SIZE];
    /* cldhashrt digests */
    uint8_t  h8[32], h16[32], h32[32], h64[32];
    uint8_t  stream64[32];
    /* empty-input digest (P6: non-NULL data + count 0 is valid) */
    uint8_t  h_empty64[32];
};

template <typename Ty>
static void fill_v1(Ty* out, size_t n) {
    Ty p = (Ty)0x123456789ABCDEF0ULL, g = (Ty)0xFEDCBA9876543210ULL;
    for (size_t i = 0; i < n; ++i) out[i] = cldiff_fast(&p, &g);
}

template <typename Ty>
static void fill_v3(Ty* out, size_t n) {
    Ty p = (Ty)0x123456789ABCDEF0ULL, g = (Ty)0xFEDCBA9876543210ULL;
    Ty w = (Ty)0x0F1E2D3C4B5A6978ULL, x = (Ty)0x8796A5B4C3D2E1F0ULL;
    for (size_t i = 0; i < n; ++i) out[i] = cldiffv3_fast(&p, &g, &w, &x);
}

template <typename Ty>
static void fill_v2(Ty* out) {
    Ty p = (Ty)0x0123456789ABCDEFULL, g = (Ty)0xFEDCBA9876543210ULL;
    Ty w = (Ty)0x0F1E2D3C4B5A6978ULL, x = (Ty)0x8796A5B4C3D2E1F0ULL;
    cldiffv2_fast(&p, &g, &w, &x, out);
}

template <typename Ty>
static void fill_v2f16(Ty* out) {
    Ty p = (Ty)0x0123456789ABCDEFULL, g = (Ty)0xFEDCBA9876543210ULL;
    Ty w = (Ty)0x0F1E2D3C4B5A6978ULL, x = (Ty)0x8796A5B4C3D2E1F0ULL;
    cldiffrt_detail::call_v2_fixed16(&p, &g, &w, &x, out);
}

static void fill_hashes(Snapshot& s) {
    static uint8_t data8[1000];
    static uint16_t data16[1000];
    static uint32_t data32[1000];
    static uint64_t data64[1000];
    for (int i = 0; i < 1000; ++i) {
        data8[i]  = (uint8_t)(i * 7 + 3);
        data16[i] = (uint16_t)(i * 2654435761u + 11);
        data32[i] = (uint32_t)(0xDEADBEEFu ^ ((uint32_t)i * 2654435761u));
        data64[i] = (uint64_t)0x9E3779B97F4A7C15ULL * (uint64_t)(i + 1);
    }
    CLDHashBlockResult8 r8;  cldhash_hash_raw8(data8, 1000, r8);
    CLDHashBlockResult16 r16; cldhash_hash_raw16(data16, 1000, r16);
    CLDHashBlockResult32 r32; cldhash_hash_raw32(data32, 1000, r32);
    CLDHashBlockResult64 r64; cldhash_hash_raw64(data64, 1000, r64);
    std::memcpy(s.h8, r8, 32);
    std::memcpy(s.h16, r16, 32);
    std::memcpy(s.h32, r32, 32);
    std::memcpy(s.h64, r64, 32);

    /* empty-input digest: non-NULL pointer + count 0 is valid (P6) */
    {
        const uint64_t one = 0;
        CLDHashBlockResult64 re;
        if (cldhash_hash_raw64(&one, 0, re) == 1U)
            std::memcpy(s.h_empty64, re, 32);
    }

    /* streaming API over the same 64-bit input */
    CLDHashStream64* st = cldhash_stream_create64();
    if (st) {
        cldhash_stream_update_bytes64(st, reinterpret_cast<const uint8_t*>(data64),
                                      sizeof(data64));
        CLDHashBlockResult64 sr;
        if (cldhash_stream_finalize64(st, sr) != 0)
            std::memcpy(s.stream64, sr, 32);
        cldhash_stream_free64(st);
    }
}

static void fill_snapshot(Snapshot& s) {
    fill_v1(s.v1_u8, 256);  fill_v3(s.v3_u8, 256);
    fill_v1(s.v1_u16, 256); fill_v3(s.v3_u16, 256);
    fill_v1(s.v1_u32, 256); fill_v3(s.v3_u32, 256);
    fill_v1(s.v1_u64, 256); fill_v3(s.v3_u64, 256);
    fill_v2(s.v2_u8);
    fill_v2(s.v2_u16);
    fill_v2(s.v2_u32);
    fill_v2(s.v2_u64);
    fill_v2f16(s.v2f16_u8);
    fill_v2f16(s.v2f16_u16);
    fill_v2f16(s.v2f16_u32);
    fill_v2f16(s.v2f16_u64);
    fill_hashes(s);
}

/* ------------------------------------------------------------------------- */
/* Speed measurement per backend                                              */
/* ------------------------------------------------------------------------- */

struct Speed {
    double v1_gbps, v2_gbps, v3_gbps;
};

template <typename Ty>
static double bench_v1(double seconds) {
    using clock = std::chrono::steady_clock;
    Ty p = 1, g = 2;
    uint64_t sink = 0;
    auto t0 = clock::now();
    double elapsed = 0.0;
    uint64_t bytes = 0;
    const uint64_t batch = 4096;
    do {
        for (uint64_t i = 0; i < batch; ++i) sink ^= cldiff_fast(&p, &g);
        bytes += batch * sizeof(Ty);
        elapsed = std::chrono::duration<double>(clock::now() - t0).count();
    } while (elapsed < seconds);
    if (sink == 0x1234) std::printf("!\n");
    return (double)bytes / elapsed / 1e9;
}

template <typename Ty>
static double bench_v3(double seconds) {
    using clock = std::chrono::steady_clock;
    Ty p = 1, g = 2, w = 3, x = 4;
    uint64_t sink = 0;
    auto t0 = clock::now();
    double elapsed = 0.0;
    uint64_t bytes = 0;
    const uint64_t batch = 4096;
    do {
        for (uint64_t i = 0; i < batch; ++i) sink ^= cldiffv3_fast(&p, &g, &w, &x);
        bytes += batch * sizeof(Ty);
        elapsed = std::chrono::duration<double>(clock::now() - t0).count();
    } while (elapsed < seconds);
    if (sink == 0x1234) std::printf("!\n");
    return (double)bytes / elapsed / 1e9;
}

static double bench_v2(double seconds) {
    using clock = std::chrono::steady_clock;
    uint64_t p = 1, g = 2, w = 3, x = 4;
    alignas(64) uint64_t block[CLDIFFRT_V2_BLOCK_SIZE];
    uint64_t sink = 0;
    auto t0 = clock::now();
    double elapsed = 0.0;
    uint64_t bytes = 0;
    do {
        cldiffv2_fast(&p, &g, &w, &x, block);
        sink ^= block[0] ^ block[CLDIFFRT_V2_BLOCK_SIZE - 1];
        bytes += sizeof(block);
        elapsed = std::chrono::duration<double>(clock::now() - t0).count();
    } while (elapsed < seconds);
    if (sink == 0x1234) std::printf("!\n");
    return (double)bytes / elapsed / 1e9;
}

static Speed bench_backend(double seconds) {
    Speed s;
    s.v1_gbps = bench_v1<uint64_t>(seconds);
    s.v2_gbps = bench_v2(seconds);
    s.v3_gbps = bench_v3<uint64_t>(seconds);
    return s;
}

/* ------------------------------------------------------------------------- */
/* main                                                                       */
/* ------------------------------------------------------------------------- */

static int g_failures = 0;

static bool cmp_section(const char* backend, const char* what,
                        const void* a, const void* b, size_t n) {
    if (std::memcmp(a, b, n) == 0) return true;
    std::printf("  [FAIL] backend=%s section=%s (byte mismatch)\n", backend, what);
    ++g_failures;
    return false;
}

int main() {
    std::printf("=== cldiffrt runtime backend equivalence test ===\n");
    std::printf("initial backend: %s\n\n",
                cldiffrt_backend_name(cldiffrt_get_backend()));

    /* API contract checks */
    if (cldiffrt_get_backend() != CLDIFFRT_BACKEND_SCALAR) {
        std::printf("[FAIL] default backend must be CLDIFFRT_BACKEND_SCALAR\n");
        return 1;
    }
    if (cldiffrt_set_backend(static_cast<cldiffrt_backend_t>(42)) >= 0) {
        std::printf("[FAIL] out-of-range backend must be rejected (< 0)\n");
        return 1;
    }
    if (cldhashrt_set_backend(static_cast<cldiffrt_backend_t>(42)) >= 0) {
        std::printf("[FAIL] cldhashrt out-of-range backend must be rejected\n");
        return 1;
    }
    std::printf("[OK] default=scalar, invalid backend rejected\n");

    const cldiffrt_backend_t order[4] = {
        CLDIFFRT_BACKEND_SCALAR,
        CLDIFFRT_BACKEND_SSE2,
        CLDIFFRT_BACKEND_AVX2,
        CLDIFFRT_BACKEND_AVX512
    };

    /* Reference snapshot from the default scalar backend. */
    Snapshot ref;
    std::memset(&ref, 0, sizeof(ref));
    fill_snapshot(ref);

    std::printf("%-8s %-10s %10s %10s %10s\n",
                "backend", "status", "v1 GB/s", "v2 GB/s", "v3 GB/s");
    std::printf("-------------------------------------------------------\n");

    for (int i = 0; i < 4; ++i) {
        cldiffrt_backend_t be = order[i];
        const char* name = cldiffrt_backend_name(be);

        if (!cldiffrt_backend_available(be)) {
            std::printf("%-8s %-10s (not built into this configuration)\n",
                        name, "skip");
            continue;
        }
        if (!backend_supported_by_cpu(be)) {
            std::printf("%-8s %-10s (CPU lacks this ISA - not selected)\n",
                        name, "skip");
            continue;
        }
        if (cldiffrt_set_backend(be) != 0) {
            std::printf("%-8s %-10s (set_backend failed)\n", name, "FAIL");
            ++g_failures;
            continue;
        }
        if (cldiffrt_get_backend() != be || cldhashrt_get_backend() != be) {
            std::printf("%-8s %-10s (get_backend mismatch)\n", name, "FAIL");
            ++g_failures;
            continue;
        }

        Snapshot cur;
        std::memset(&cur, 0, sizeof(cur));
        fill_snapshot(cur);

        cmp_section(name, "cldiff v1 u8",  cur.v1_u8,  ref.v1_u8,  sizeof(ref.v1_u8));
        cmp_section(name, "cldiff v1 u16", cur.v1_u16, ref.v1_u16, sizeof(ref.v1_u16));
        cmp_section(name, "cldiff v1 u32", cur.v1_u32, ref.v1_u32, sizeof(ref.v1_u32));
        cmp_section(name, "cldiff v1 u64", cur.v1_u64, ref.v1_u64, sizeof(ref.v1_u64));
        cmp_section(name, "cldiff v2 u8",  cur.v2_u8,  ref.v2_u8,  sizeof(ref.v2_u8));
        cmp_section(name, "cldiff v2 u16", cur.v2_u16, ref.v2_u16, sizeof(ref.v2_u16));
        cmp_section(name, "cldiff v2 u32", cur.v2_u32, ref.v2_u32, sizeof(ref.v2_u32));
        cmp_section(name, "cldiff v2 u64", cur.v2_u64, ref.v2_u64, sizeof(ref.v2_u64));
        cmp_section(name, "cldiff v3 u8",  cur.v3_u8,  ref.v3_u8,  sizeof(ref.v3_u8));
        cmp_section(name, "cldiff v3 u16", cur.v3_u16, ref.v3_u16, sizeof(ref.v3_u16));
        cmp_section(name, "cldiff v3 u32", cur.v3_u32, ref.v3_u32, sizeof(ref.v3_u32));
        cmp_section(name, "cldiff v3 u64", cur.v3_u64, ref.v3_u64, sizeof(ref.v3_u64));
        cmp_section(name, "cldhash u8",    cur.h8,     ref.h8,     32);
        cmp_section(name, "cldhash u16",   cur.h16,    ref.h16,    32);
        cmp_section(name, "cldhash u32",   cur.h32,    ref.h32,    32);
        cmp_section(name, "cldhash u64",   cur.h64,    ref.h64,    32);
        cmp_section(name, "cldhash stream u64", cur.stream64, ref.stream64, 32);
        cmp_section(name, "cldhash empty u64", cur.h_empty64, ref.h_empty64, 32);
        cmp_section(name, "cldiffv2 fixed16 u8",
                    cur.v2f16_u8, ref.v2f16_u8, sizeof(ref.v2f16_u8));
        cmp_section(name, "cldiffv2 fixed16 u16",
                    cur.v2f16_u16, ref.v2f16_u16, sizeof(ref.v2f16_u16));
        cmp_section(name, "cldiffv2 fixed16 u32",
                    cur.v2f16_u32, ref.v2f16_u32, sizeof(ref.v2f16_u32));
        cmp_section(name, "cldiffv2 fixed16 u64",
                    cur.v2f16_u64, ref.v2f16_u64, sizeof(ref.v2f16_u64));

        Speed sp = bench_backend(0.25);
        std::printf("%-8s %-10s %10.3f %10.3f %10.3f\n",
                    name, "identical", sp.v1_gbps, sp.v2_gbps, sp.v3_gbps);
    }

    /* Restore the safe default before exiting. */
    cldiffrt_set_backend(CLDIFFRT_BACKEND_SCALAR);

    std::printf("\n");
    if (g_failures == 0) {
        std::printf("PASS: all available backends are byte-identical "
                    "(cldiff v1/v2/v3 + fixed16 x u8/u16/u32/u64 + "
                    "cldhashrt digests incl. empty input).\n");
        return 0;
    }
    std::printf("FAILED: %d section mismatch(es).\n", g_failures);
    return 1;
}
