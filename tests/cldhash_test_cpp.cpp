/*
 * CLDiffRT test - cldhash family self-check in C++20.
 *
 * Purpose:
 *   Exercises the cldhashrt C++ surface (the CLDHashIntType concept,
 *   std::string helpers, template overloads) end to end, verifies the
 *   reference digest vectors captured from the original single-header
 *   cldhash, and re-runs everything under each runtime backend to prove
 *   the dispatcher never changes a single digest byte. Mirrors
 *   tests/cldhash_test_c11.c so the C and C++ APIs stay in lockstep.
 *
 * Role in the cldiffrt test suite:
 *   C++ coverage of cldhashrt.h (extern "C" core + hosted C++20
 *   templates) + backend-equivalence guard for the hash family.
 *
 * Requirements:
 *   - C++20 compiler, links against the cldiffrt/cldhashrt units.
 *
 * Compatibility:
 *   - C++ only (validates the template layer as seen from C++ code).
 */

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>

#include "cldhashrt.h"

static const char* REF_RAW64 =
    "94051c03fbee6e5948ef0988e144041905cad053adf9d3f88d10480703273879";
static const char* REF_RAW8 =
    "e0d3a61a4d89df407be97160b1ac96718530b1d995da2bcb01f77506bd81ea4c";
static const char* REF_STRING64 =
    "596eeefb031c0594190444e18809ef48f8d3f9ad53d0ca05793827030748108d";
static const char* REF_FULLSTRING64 =
    "CLDH1/64/2/596eeefb031c0594190444e18809ef48f8d3f9ad53d0ca05793827030748108d";

static int g_failures = 0;

static void expect_eq(const char* what, const std::string& got, const std::string& want) {
    if (got != want) {
        std::printf("  [FAIL] %s\n        got  %s\n        want %s\n",
                    what, got.c_str(), want.c_str());
        ++g_failures;
    } else {
        std::printf("  [OK]   %s\n", what);
    }
}

static void* test_malloc(std::size_t n) { return std::malloc(n); }
static void test_free(void* p) { std::free(p); }

static std::string hex_of(const uint8_t* bytes, std::size_t n) {
    static const char c[] = "0123456789abcdef";
    std::string out(n * 2, '0');
    for (std::size_t i = 0; i < n; ++i) {
        out[i * 2]     = c[bytes[i] >> 4];
        out[i * 2 + 1] = c[bytes[i] & 0x0F];
    }
    return out;
}

/* Template helpers exercising the C++20 concept-bound API. */
template <CLDHashIntType Ty>
static std::string hash_string_typed(const Ty* data, std::size_t count) {
    return cldhash_hash_string(data, count);
}

template <CLDHashIntType Ty>
static std::size_t hash_raw_typed(const Ty* data, std::size_t count,
                                  CLDHashBlockResult<Ty> out) {
    return cldhash_hash_raw(data, count, out);
}

static void run_suite(cldiffrt_backend_t be) {
    const char* name = cldhashrt_backend_name(be);
    std::printf("backend '%s':\n", name);

    if (cldhashrt_set_backend(be) != 0) {
        std::printf("  [FAIL] cldhashrt_set_backend\n");
        ++g_failures;
        return;
    }

    static uint8_t data8[1000];
    static uint64_t data64[4096];
    for (int i = 0; i < 1000; ++i) data8[i] = static_cast<uint8_t>(i * 7 + 3);
    for (int i = 0; i < 4096; ++i)
        data64[i] = 0x9E3779B97F4A7C15ULL * static_cast<uint64_t>(i + 1);

    CLDHashBlockResult8 r8{};
    if (hash_raw_typed(data8, 1000, r8) == 0) {
        std::printf("  [FAIL] hash_raw<uint8_t>\n");
        ++g_failures;
    } else {
        expect_eq("hash_raw<uint8_t> vector", hex_of(reinterpret_cast<const uint8_t*>(r8), 32), REF_RAW8);
    }

    CLDHashBlockResult64 r64{};
    hash_raw_typed(data64, 4096, r64);
    expect_eq("hash_raw<uint64_t> vector", hex_of(reinterpret_cast<const uint8_t*>(r64), 32), REF_RAW64);

    /* std::string helper from the template layer */
    std::string s = hash_string_typed(data64, 4096);
    expect_eq("cldhash_hash_string<uint64_t>", s, REF_STRING64);

    std::string full = cldhash_hash_fullstring(data64, 4096);
    expect_eq("cldhash_hash_fullstring<uint64_t>", full, REF_FULLSTRING64);

    /* stream API */
    CLDHashStream64* st = cldhash_stream_create64();
    if (!st) {
        std::printf("  [FAIL] stream_create64\n");
        ++g_failures;
    } else {
        cldhash_stream_update_bytes64(st, reinterpret_cast<const uint8_t*>(data64),
                                      sizeof data64);
        CLDHashBlockResult64 sr{};
        std::size_t layers = cldhash_stream_finalize64(st, sr);
        if (layers == 0) {
            std::printf("  [FAIL] stream_finalize64\n");
            ++g_failures;
        } else {
            expect_eq("stream64 == hash_raw64", hex_of(reinterpret_cast<const uint8_t*>(sr), 32), REF_RAW64);
        }
        cldhash_stream_free64(st);
    }
}

int main() {
    std::printf("=== cldhashrt C++20 test ===\n");
    cldhash_set_allocators(test_malloc, test_free);

    static_assert(CLDHashIntType<uint8_t>);
    static_assert(CLDHashIntType<uint64_t>);
    static_assert(!CLDHashIntType<bool>);

    if (cldiffrt_get_backend() != CLDIFFRT_BACKEND_SCALAR) {
        std::printf("[FAIL] default backend must be scalar\n");
        return 1;
    }

    const cldiffrt_backend_t order[4] = {
        CLDIFFRT_BACKEND_SCALAR,
        CLDIFFRT_BACKEND_SSE2,
        CLDIFFRT_BACKEND_AVX2,
        CLDIFFRT_BACKEND_AVX512
    };
    for (int i = 0; i < 4; ++i) {
        if (!cldhashrt_backend_available(order[i])) continue;
        run_suite(order[i]);
    }
    cldhashrt_set_backend(CLDIFFRT_BACKEND_SCALAR);

    if (g_failures == 0) {
        std::printf("PASS: cldhash C++ vectors match the original on every backend.\n");
        return 0;
    }
    std::printf("FAILED: %d check(s).\n", g_failures);
    return 1;
}
