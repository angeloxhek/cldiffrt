/*
 * CLDiffRT test - cldhash family self-check in pure C11.
 *
 * Purpose:
 *   Exercises the cldhashrt public C11 API end to end: allocator hooks,
 *   one-shot hashing (cldhash_hash_raw*), string/fullstring encoding and
 *   the streaming API for all word widths (u8/u16/u32/u64), verifies the
 *   digests against the reference vectors captured from the original
 *   single-header cldhash, and re-runs everything under each runtime
 *   backend to prove the dispatcher never changes a single digest byte.
 *
 * Role in the cldiffrt test suite:
 *   C-language coverage of cldhashrt.h (the _Generic-free, type-suffixed
 *   surface) + backend-equivalence guard for the hash family.
 *
 * Requirements:
 *   - C11 compiler, links against the cldiffrt/cldhashrt units.
 *
 * Compatibility:
 *   - C only (validates the extern "C" surface as seen from plain C).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "cldhashrt.h"

/* Reference digests from the original cldhash (byte-exact vectors). */
static const char* REF_RAW64 =
    "94051c03fbee6e5948ef0988e144041905cad053adf9d3f88d10480703273879";
static const char* REF_RAW8 =
    "e0d3a61a4d89df407be97160b1ac96718530b1d995da2bcb01f77506bd81ea4c";
static const char* REF_RAW16 =
    "970705d65fa6baff380fe83531e3f682232bf2c3ab34277df15ad707661ec9a0";
static const char* REF_RAW32 =
    "9f6db1f33f7da5742d4a076abbbbe55ce15aec5395145cf2d7e8c10f02600679";
static const char* REF_STRING64 =
    "596eeefb031c0594190444e18809ef48f8d3f9ad53d0ca05793827030748108d";
static const char* REF_FULLSTRING64 =
    "CLDH1/64/2/596eeefb031c0594190444e18809ef48f8d3f9ad53d0ca05793827030748108d";

static int g_failures = 0;

static void expect_eq(const char* what, const char* got, const char* want) {
    if (strcmp(got, want) != 0) {
        printf("  [FAIL] %s\n        got  %s\n        want %s\n", what, got, want);
        ++g_failures;
    } else {
        printf("  [OK]   %s\n", what);
    }
}

static void to_hex(const uint8_t* bytes, size_t n, char* out) {
    static const char c[] = "0123456789abcdef";
    for (size_t i = 0; i < n; ++i) {
        out[i * 2]     = c[bytes[i] >> 4];
        out[i * 2 + 1] = c[bytes[i] & 0x0F];
    }
    out[n * 2] = '\0';
}

static void* test_malloc(size_t n) { return malloc(n); }
static void test_free(void* p) { free(p); }

static void run_suite(cldiffrt_backend_t be) {
    const char* name = cldhashrt_backend_name(be);
    printf("backend '%s':\n", name);

    if (cldhashrt_set_backend(be) != 0) {
        printf("  [FAIL] cldhashrt_set_backend\n");
        ++g_failures;
        return;
    }

    static uint8_t  data8[1000];
    static uint16_t data16[5000];
    static uint32_t data32[3000];
    static uint64_t data64[4096];
    char hexbuf[129];

    for (int i = 0; i < 1000; ++i) data8[i] = (uint8_t)(i * 7 + 3);
    for (int i = 0; i < 5000; ++i) data16[i] = (uint16_t)(i * 31 + 7);
    for (int i = 0; i < 3000; ++i) data32[i] = 0xDEADBEEFu ^ ((uint32_t)i * 2654435761u);
    for (int i = 0; i < 4096; ++i) data64[i] = 0x9E3779B97F4A7C15ULL * (uint64_t)(i + 1);

    CLDHashBlockResult8 r8;
    if (cldhash_hash_raw8(data8, 1000, r8) == 0) {
        printf("  [FAIL] hash_raw8\n"); ++g_failures;
    } else {
        to_hex(r8, 32, hexbuf);
        expect_eq("hash_raw8 vector", hexbuf, REF_RAW8);
    }

    CLDHashBlockResult16 r16;
    cldhash_hash_raw16(data16, 5000, r16);
    to_hex((const uint8_t*)r16, 32, hexbuf);
    expect_eq("hash_raw16 vector", hexbuf, REF_RAW16);

    CLDHashBlockResult32 r32;
    cldhash_hash_raw32(data32, 3000, r32);
    to_hex((const uint8_t*)r32, 32, hexbuf);
    expect_eq("hash_raw32 vector", hexbuf, REF_RAW32);

    CLDHashBlockResult64 r64;
    cldhash_hash_raw64(data64, 4096, r64);
    to_hex((const uint8_t*)r64, 32, hexbuf);
    expect_eq("hash_raw64 vector", hexbuf, REF_RAW64);

    /* string + fullstring layers */
    char str[256];
    if (!cldhash_hash_string64(data64, 4096, str, sizeof str)) {
        printf("  [FAIL] hash_string64\n"); ++g_failures;
    } else {
        expect_eq("hash_string64 hex", str, REF_STRING64);
    }

    char full[256];
    if (!cldhash_hash_fullstring64(data64, 4096, full, sizeof full)) {
        printf("  [FAIL] hash_fullstring64\n"); ++g_failures;
    } else {
        expect_eq("hash_fullstring64 format", full, REF_FULLSTRING64);
    }

    /* streaming API must converge to the one-shot digest */
    CLDHashStream64* st = cldhash_stream_create64();
    if (!st) {
        printf("  [FAIL] stream_create64\n"); ++g_failures;
    } else {
        if (!cldhash_stream_update_bytes64(st, (const uint8_t*)data64, sizeof data64)) {
            printf("  [FAIL] stream_update_bytes64\n"); ++g_failures;
        }
        CLDHashBlockResult64 sr;
        size_t layers = cldhash_stream_finalize64(st, sr);
        if (layers == 0) {
            printf("  [FAIL] stream_finalize64\n"); ++g_failures;
        } else {
            to_hex((const uint8_t*)sr, 32, hexbuf);
            expect_eq("stream64 == hash_raw64", hexbuf, REF_RAW64);
        }
        cldhash_stream_free64(st);
    }

    /* struct API */
    CLDHashResult64 res;
    if (!cldhash_hash_struct64(data64, 4096, &res) || res.magic != CLDHASHRT_H_MAGIC ||
        res.bits != 64 || res.layers == 0) {
        printf("  [FAIL] hash_struct64\n"); ++g_failures;
    } else {
        printf("  [OK]   hash_struct64 (magic/bits/layers)\n");
    }
}

int main(void) {
    printf("=== cldhashrt C11 test ===\n");
    cldhash_set_allocators(test_malloc, test_free);

    if (cldiffrt_get_backend() != CLDIFFRT_BACKEND_SCALAR) {
        printf("[FAIL] default backend must be scalar\n");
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

    /* allocator hooks: NULL hooks must make one-shot hashing fail cleanly */
    cldhash_set_allocators(NULL, NULL);
    CLDHashBlockResult64 dead;
    static uint64_t probe[64] = { 1, 2, 3 };
    if (cldhash_hash_raw64(probe, 64, dead) != 0) {
        printf("[FAIL] hash without allocators must return 0\n");
        ++g_failures;
    } else {
        printf("[OK]   NULL allocator hooks handled\n");
    }
    cldhash_set_allocators(test_malloc, test_free);

    if (g_failures == 0) {
        printf("PASS: cldhash C11 vectors match the original on every backend.\n");
        return 0;
    }
    printf("FAILED: %d check(s).\n", g_failures);
    return 1;
}
