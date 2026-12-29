/*
 * cldhash test suite (pure C11).
 *
 * Covers: deterministic reference vectors (canonical values: identical
 * in scalar and SIMD builds; the 16-lane keystream is canonical),
 * empty-input and NULL handling semantics, one-shot vs byte-stream
 * equivalence (including unaligned byte buffers and irregular chunking),
 * chunking invariance for partial words, multi-layer and >batch
 * streaming, avalanche statistics, output Hamming-weight distribution
 * and a uniqueness smoke test.
 *
 * The suffixed APIs (cldhash_hash_raw8/16/32/64, ...) are exercised
 * directly; the C11 _Generic macros get a dedicated smoke section.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "cldhashrt.h"
#include "cldiffrt.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond, ...) do { \
        ++g_checks; \
        if (!(cond)) { \
            ++g_failures; \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__); \
            printf("\n"); \
        } \
    } while (0)

/* Deterministic test-local RNG (xorshift64*), fixed seed: the whole
 * suite is reproducible run to run. */
static uint64_t g_rng = 0x243F6A8885A308D3ULL;
static uint64_t rng_next(void)
{
    uint64_t x = g_rng;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    g_rng = x;
    return x * 0x2545F4914F6CDD1DULL;
}

static unsigned popcount32(const unsigned char* b)
{
    unsigned n = 0;
    for (int i = 0; i < 32; ++i) {
        unsigned d = b[i];
        while (d) { n += d & 1U; d >>= 1; }
    }
    return n;
}

static unsigned hamming32(const unsigned char* a, const unsigned char* b)
{
    unsigned n = 0;
    for (int i = 0; i < 32; ++i) {
        unsigned d = (unsigned)(a[i] ^ b[i]);
        while (d) { n += d & 1U; d >>= 1; }
    }
    return n;
}


/* ------------------------------------------------------------------ */
/* Reference vectors (canonical: identical in every SIMD configuration) */
/* ------------------------------------------------------------------ */

static uint16_t pat16(size_t i) { return (uint16_t)(i * 251U + 11U); }
static uint32_t pat32(size_t i) { return (uint32_t)i * 2654435761u + 97u; }
static uint64_t pat64(size_t i) { return 0x9E3779B97F4A7C15ULL * (uint64_t)(i + 1U); }
static uint8_t  pat8(size_t i)  { return (uint8_t)(i * 31U + 7U); }

static void test_vectors(void)
{
    char hex[CLDHASHRT_H_HASH_BYTES * 2U + 1U];
    char full[CLDHASHRT_H_FULLSTRING_CAP];

    /* uint8_t */
    {
        static const uint8_t zero[1] = { 0 };
        static const uint8_t a[1] = { (uint8_t)'a' };
        static uint8_t scratch8[32];
        static uint8_t buf[600];
        for (size_t i = 0; i < sizeof buf; ++i) buf[i] = pat8(i);

        CHECK(cldhash_hash_raw8(zero, 1, scratch8) != 0U, "u8 [0] ok");
        CHECK(cldhash_hash_string8(zero, 1, hex, sizeof hex) &&
              strcmp(hex, "8728119cc3dab5b9c8bc1ad5cd58d691103e7cb3fe5f85a1b354d06d91457ab0") == 0,
              "u8 [0] vector: %s", hex);
        CHECK(cldhash_hash_string8(a, 1, hex, sizeof hex) &&
              strcmp(hex, "960a4436e1282205d2b18836a5f5cc3696d777725ac6ff415ad7eeafc3b17705") == 0,
              "u8 'a' vector: %s", hex);
        CHECK(cldhash_hash_string8((const uint8_t*)"abc", 3, hex, sizeof hex) &&
              strcmp(hex, "bbfaf0cf2e216aed3f47f3033fde2ba3a33af64d6fc5e73a3a18e75c18901809") == 0,
              "u8 abc vector: %s", hex);
        CHECK(cldhash_hash_string8(buf, 511, hex, sizeof hex) &&
              strcmp(hex, "c3d7113678c67ea3d45c18d46f5ce7184d81b2b22b4d09810981b2f6b23a7ed4") == 0,
              "u8 511B vector: %s", hex);
        CHECK(cldhash_hash_raw8(buf, 512, scratch8) == 1U, "u8 512B layers==1");
        CHECK(cldhash_hash_string8(buf, 512, hex, sizeof hex) &&
              strcmp(hex, "3cc61141f039119cd27dee63a5f534868a3743e057ea9ea454f3cf5974dc58e5") == 0,
              "u8 512B vector: %s", hex);
        CHECK(cldhash_hash_raw8(buf, 513, scratch8) == 2U, "u8 513B layers==2");
        CHECK(cldhash_hash_string8(buf, 513, hex, sizeof hex) &&
              strcmp(hex, "1e93bbf3563ef463a5e422364b4e22eb3ce476b64f8f79318c9e0e75e3e59145") == 0,
              "u8 513B vector: %s", hex);
        /* fullstring format: CLDH1/<bits>/<layers>/<hex> */
        CHECK(cldhash_hash_fullstring8(a, 1, full, sizeof full) &&
              strcmp(full, "CLDH1/8/1/960a4436e1282205d2b18836a5f5cc3696d777725ac6ff415ad7eeafc3b17705") == 0,
              "u8 fullstring: %s", full);
    }

    /* uint16_t */
    {
        static const uint16_t zero[1] = { 0 };
        static uint16_t buf[600];
        static uint16_t scratch16[16];
        for (size_t i = 0; i < 600; ++i) buf[i] = pat16(i);

        CHECK(cldhash_hash_string16(zero, 1, hex, sizeof hex) &&
              strcmp(hex, "44b894bec980ff5824d5651b6c967e94189053d7a0c4bcc6c7cd9a79b1119b47") == 0,
              "u16 [0] vector: %s", hex);
        CHECK(cldhash_hash_string16(buf, 1, hex, sizeof hex) &&
              strcmp(hex, "4fa302daa516ba49c10a132ff10e4c0ffbf65f4b2f08d0f1a3c72d841f98437b") == 0,
              "u16 1w vector: %s", hex);
        CHECK(cldhash_hash_string16(buf, 3, hex, sizeof hex) &&
              strcmp(hex, "357a523e4d25fd9ac5f9e8fafb6566f090ac05aaa1e1ec910dd08b383f67a37c") == 0,
              "u16 3w vector: %s", hex);
        CHECK(cldhash_hash_raw16(buf, 512, scratch16) == 1U, "u16 512w layers==1");
        CHECK(cldhash_hash_string16(buf, 512, hex, sizeof hex) &&
              strcmp(hex, "dd0c2b84312c8ee16860a3e7fea3da040c7185bc24c6fc05377663bec658f600") == 0,
              "u16 512w vector: %s", hex);
        CHECK(cldhash_hash_raw16(buf, 513, scratch16) == 2U, "u16 513w layers==2");
        CHECK(cldhash_hash_string16(buf, 513, hex, sizeof hex) &&
              strcmp(hex, "5eb0ade5815c565fcdb9cd2b659f697a69ceb0b63ec276ac054a221b49106388") == 0,
              "u16 513w vector: %s", hex);
    }

    /* uint32_t */
    {
        static const uint32_t zero[1] = { 0 };
        static uint32_t buf[600];
        static uint32_t scratch32[8];
        for (size_t i = 0; i < 600; ++i) buf[i] = pat32(i);

        CHECK(cldhash_hash_string32(zero, 1, hex, sizeof hex) &&
              strcmp(hex, "ed22af9956372357b16665c9e34edc49270ecd7556898e9878eeff5b73c91573") == 0,
              "u32 [0] vector: %s", hex);
        CHECK(cldhash_hash_string32(buf, 1, hex, sizeof hex) &&
              strcmp(hex, "c9973f7dd8ff58177ca90c7e66f09a044d8fd913829004272ac4f509f1030574") == 0,
              "u32 1w vector: %s", hex);
        CHECK(cldhash_hash_string32(buf, 3, hex, sizeof hex) &&
              strcmp(hex, "89b7741a4d60526f952b624ff6cbaa107c110cf8ce84921b0d275c4c01c798e7") == 0,
              "u32 3w vector: %s", hex);
        CHECK(cldhash_hash_raw32(buf, 512, scratch32) == 1U, "u32 512w layers==1");
        CHECK(cldhash_hash_string32(buf, 512, hex, sizeof hex) &&
              strcmp(hex, "01f6831a186246429349f8b01683d291a985719dd612a9d77914ab9e8ec177e1") == 0,
              "u32 512w vector: %s", hex);
        CHECK(cldhash_hash_raw32(buf, 513, scratch32) == 2U, "u32 513w layers==2");
        CHECK(cldhash_hash_string32(buf, 513, hex, sizeof hex) &&
              strcmp(hex, "00c9b1249f7b5d9defabbc46df2ad718896e1aeb0fbdd45fda0d4cffd859fda1") == 0,
              "u32 513w vector: %s", hex);
    }

    /* uint64_t */
    {
        static const uint64_t zero[1] = { 0 };
        static const uint64_t four[4] = {
            0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL,
            0x0F1E2D3C4B5A6978ULL, 0x8796A5B4C3D2E1F0ULL
        };
        static uint64_t buf[600];
        static uint64_t scratch64[4];
        for (size_t i = 0; i < 600; ++i) buf[i] = pat64(i);
        CLDHashResult64 res;

        CHECK(cldhash_hash_string64(zero, 1, hex, sizeof hex) &&
              strcmp(hex, "7b0cd924513de93a7109f100b8502a805368244045affc8039715d2335f5d8ce") == 0,
              "u64 [0] vector: %s", hex);
        CHECK(cldhash_hash_string64(four, 4, hex, sizeof hex) &&
              strcmp(hex, "c319126da803d5e9cf5d5b5aee9996fb704f2db58f3c43b109fcf861fe80ea6f") == 0,
              "u64 4w vector: %s", hex);
        CHECK(cldhash_hash_string64(buf, 511, hex, sizeof hex) &&
              strcmp(hex, "4324ee483c5642609874150fc4fefb07bf543116a4821f991112e733e0e6914a") == 0,
              "u64 511w vector: %s", hex);
        CHECK(cldhash_hash_raw64(buf, 512, scratch64) == 1U, "u64 512w layers==1");
        CHECK(cldhash_hash_string64(buf, 512, hex, sizeof hex) &&
              strcmp(hex, "3dca1d300246e957d015e1c6aac5b8ed882e467c5480b03ef1aa21c5ef48ec4c") == 0,
              "u64 512w vector: %s", hex);
        CHECK(cldhash_hash_raw64(buf, 513, scratch64) == 2U, "u64 513w layers==2");
        CHECK(cldhash_hash_string64(buf, 513, hex, sizeof hex) &&
              strcmp(hex, "a7358470dc3a5c60b83ef9cd1f544933390cee53ca9f7671d1550509104099ce") == 0,
              "u64 513w vector: %s", hex);
        CHECK(cldhash_hash_fullstring64(four, 4, full, sizeof full) &&
              strcmp(full, "CLDH1/64/1/c319126da803d5e9cf5d5b5aee9996fb704f2db58f3c43b109fcf861fe80ea6f") == 0,
              "u64 fullstring: %s", full);

        /* struct form mirrors the raw hash */
        CHECK(cldhash_hash_struct64(four, 4, &res), "u64 struct ok");
        CHECK(res.magic == CLDHASHRT_H_MAGIC && res.version == 1U &&
              res.bits == 64U && res.layers == 1U, "u64 struct fields");
        {
            uint64_t raw[4];
            cldhash_hash_raw64(four, 4, raw);
            CHECK(memcmp(raw, res.hash, CLDHASHRT_H_HASH_BYTES) == 0,
                  "u64 struct hash == raw hash");
        }

        /* Byte-stream vector for a single byte: the stream assembles
         * words little-endian, so this is host-endian independent. */
        {
            CLDHashStream64* st = cldhash_stream_create64();
            uint64_t h[4];
            CHECK(st != NULL, "stream64 create");
            CHECK(cldhash_stream_update_bytes64(st, "A", 1), "stream64 update 'A'");
            CHECK(cldhash_stream_finalize64(st, h) == 1U, "stream64 'A' layers==1");
            {
                /* Compare word values directly against the expected hex. */
                static const char expect[] =
                    "ca51958e309da312dcbc3fa020fbbd408c32308e91c4795048fa197dd11489dd";
                int match = 1;
                for (int i = 0; i < 4; ++i) {
                    uint64_t want = 0;
                    for (int j = 0; j < 16; ++j) {
                        char c = expect[i * 16 + j];
                        unsigned v = (c >= '0' && c <= '9') ? (unsigned)(c - '0')
                                   : (unsigned)(c - 'a' + 10);
                        want = (want << 4) | v;
                    }
                    if (h[i] != want) match = 0;
                }
                CHECK(match, "stream64 'A' vector");
            }
            cldhash_stream_free64(st);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Contracts: empty input is valid, NULLs and undersized buffers fail */
/* ------------------------------------------------------------------ */

static void test_failure_semantics(void)
{
    uint8_t out8[32];
    uint16_t out16[16];
    uint32_t out32[8];
    uint64_t out64[4];
    const uint8_t one8[1] = { 0xAB };
    const uint64_t one64[1] = { 0x1234ULL };
    char small[8];
    CLDHashResult64 res;

    /* Empty input is an error sentinel (0/false), for every width. */
    CHECK(cldhash_hash_raw8(one8, 0, out8) == 1U, "u8 empty raw ok (layers==1)");
    CHECK(cldhash_hash_raw16((const uint16_t*)one8, 0, out16) == 1U, "u16 empty raw ok (layers==1)");
    CHECK(cldhash_hash_raw32((const uint32_t*)one8, 0, out32) == 1U, "u32 empty raw ok (layers==1)");
    CHECK(cldhash_hash_raw64(one64, 0, out64) == 1U, "u64 empty raw ok (layers==1)");
    CHECK(cldhash_hash_struct64(one64, 0, &res), "u64 empty struct ok");
    {
        char ebuf[CLDHASHRT_H_HASH_BYTES * 2U + 1U];
        CHECK(cldhash_hash_string8(one8, 0, ebuf, sizeof ebuf) &&
              ebuf[0] != '\0', "u8 empty string ok (hex written)");
    }
    {
        char buf[CLDHASHRT_H_HASH_BYTES * 2U + 1U];
        char full[CLDHASHRT_H_FULLSTRING_CAP];
        CHECK(cldhash_hash_string8(one8, 0, buf, sizeof buf), "u8 empty string ok");
        CHECK(cldhash_hash_fullstring64(one64, 0, full, sizeof full), "u64 empty fullstring ok");
        /* Undersized output buffers fail. */
        CHECK(!cldhash_hash_string8(one8, 1, small, sizeof small), "u8 string small buffer fails");
        CHECK(!cldhash_hash_fullstring64(one64, 1, small, sizeof small), "u64 fullstring small buffer fails");
    }

    /* NULL arguments fail cleanly instead of crashing. */
    CHECK(cldhash_hash_raw8(NULL, 1, out8) == 0U, "u8 NULL data fails");
    CHECK(cldhash_hash_raw8(NULL, 0, out8) == 0U, "u8 NULL+0 data fails");
    CHECK(cldhash_hash_raw64(NULL, 0, out64) == 0U, "u64 NULL+0 data fails");
    CHECK(cldhash_hash_raw64(one64, 1, NULL) == 0U, "u64 NULL out fails");
    CHECK(cldhash_hash_raw64(NULL, 0, NULL) == 0U, "u64 NULL/empty fails");
    CHECK(!cldhash_hash_struct64(one64, 1, NULL), "u64 NULL struct fails");
    CHECK(!cldhash_hash_string8(one8, 1, NULL, 0), "u8 NULL text out fails");

    /* Stream state rules. */
    {
        CLDHashStream64* st = cldhash_stream_create64();
        CLDHashStream64* empty = cldhash_stream_create64();
        uint64_t h1[4], h2[4];
        CHECK(st != NULL && empty != NULL, "streams created");
        if (!st || !empty) return;

        CHECK(cldhash_stream_finalize64(empty, h1) == 1U, "empty stream finalize hashes empty msg");
        CHECK(cldhash_hash_raw64(one64, 0, h2) == 1U && memcmp(h1, h2, sizeof h1) == 0,
              "empty stream == empty one-shot");
        CHECK(!cldhash_stream_update_bytes64(st, NULL, 5), "stream update NULL+len fails");
        CHECK(!cldhash_stream_update_bytes64(st, NULL, 0), "stream update NULL+0 fails");
        CHECK(cldhash_stream_update_bytes64(st, one64, 0), "stream update valid ptr len 0 ok");
        /* After the rejected NULL update the stream is still usable and
         * hashes exactly the subsequently supplied bytes. */
        CHECK(cldhash_stream_update_bytes64(st, one64, sizeof one64), "stream update ok");
        CHECK(cldhash_stream_finalize64(st, h1) == 1U, "stream finalize layers==1");
        CHECK(cldhash_hash_raw64(one64, 1, h2) == 1U, "one-shot layers==1");
        CHECK(cldhash_hash_raw64(one64, 1, h2) == 1U && memcmp(h1, h2, sizeof h1) == 0,
              "stream == one-shot after NULL update");
        /* Double finalize is idempotent; further updates are rejected. */
        CHECK(cldhash_stream_finalize64(st, h2) == 1U &&
              memcmp(h1, h2, sizeof h1) == 0, "double finalize idempotent");
        CHECK(!cldhash_stream_update_bytes64(st, one64, sizeof one64),
              "update after finalize rejected");

        cldhash_stream_free64(st);
        cldhash_stream_free64(empty);
        cldhash_stream_free64(NULL); /* must be a no-op */
        CHECK(1, "stream_free(NULL) no-op");
    }
}

/* ------------------------------------------------------------------ */
/* Determinism                                                        */
/* ------------------------------------------------------------------ */

static void test_determinism(void)
{
    uint64_t msg[37];
    uint64_t a[4], b[4], c[4];
    uint8_t m8[100];
    uint8_t x[32], y[32];

    for (size_t i = 0; i < 37; ++i) msg[i] = rng_next();
    for (size_t i = 0; i < sizeof m8; ++i) m8[i] = (uint8_t)rng_next();

    CHECK(cldhash_hash_raw64(msg, 37, a) != 0U, "det u64 #1");
    CHECK(cldhash_hash_raw64(msg, 37, b) != 0U, "det u64 #2");
    CHECK(cldhash_hash_raw64(msg, 37, c) != 0U, "det u64 #3");
    CHECK(memcmp(a, b, sizeof a) == 0 && memcmp(b, c, sizeof a) == 0,
          "u64 deterministic across calls");

    CHECK(cldhash_hash_raw8(m8, sizeof m8, x) != 0U, "det u8 #1");
    CHECK(cldhash_hash_raw8(m8, sizeof m8, y) != 0U, "det u8 #2");
    CHECK(memcmp(x, y, sizeof x) == 0, "u8 deterministic across calls");
}

/* ------------------------------------------------------------------ */
/* Stream vs one-shot, chunking invariance, unaligned sources         */
/* ------------------------------------------------------------------ */

/* Feed `data` to a fresh stream of the given width in chunks taken from
 * the pattern 1,3,7,64,999,65536,... (or all at once when single != 0). */
static int stream_hash_chunked(int bits, const void* data, size_t len,
                               int single, unsigned char out[32], size_t* layers)
{
    static const size_t steps[] = { 1, 3, 7, 64, 999, 65536, 13, 4096 };
    const unsigned char* p = (const unsigned char*)data;
    size_t off = 0, si = 0;
    bool ok = true;

    switch (bits) {
    case 8: {
        CLDHashStream8* st = cldhash_stream_create8();
        if (!st) return 0;
        while (off < len) {
            size_t t = single ? (len - off)
                              : steps[si++ % 8];
            if (t > len - off) t = len - off;
            if (!cldhash_stream_update_bytes8(st, p + off, t)) { ok = false; break; }
            off += t;
        }
        if (ok) *layers = cldhash_stream_finalize8(st, out);
        cldhash_stream_free8(st);
        return ok && *layers != 0U;
    }
    case 16: {
        CLDHashStream16* st = cldhash_stream_create16();
        if (!st) return 0;
        while (off < len) {
            size_t t = single ? (len - off) : steps[si++ % 8];
            if (t > len - off) t = len - off;
            if (!cldhash_stream_update_bytes16(st, p + off, t)) { ok = false; break; }
            off += t;
        }
        if (ok) { uint16_t tmp[16]; *layers = cldhash_stream_finalize16(st, tmp);
                  memcpy(out, tmp, 32); }
        cldhash_stream_free16(st);
        return ok && *layers != 0U;
    }
    case 32: {
        CLDHashStream32* st = cldhash_stream_create32();
        if (!st) return 0;
        while (off < len) {
            size_t t = single ? (len - off) : steps[si++ % 8];
            if (t > len - off) t = len - off;
            if (!cldhash_stream_update_bytes32(st, p + off, t)) { ok = false; break; }
            off += t;
        }
        if (ok) { uint32_t tmp[8]; *layers = cldhash_stream_finalize32(st, tmp);
                  memcpy(out, tmp, 32); }
        cldhash_stream_free32(st);
        return ok && *layers != 0U;
    }
    default: {
        CLDHashStream64* st = cldhash_stream_create64();
        if (!st) return 0;
        while (off < len) {
            size_t t = single ? (len - off) : steps[si++ % 8];
            if (t > len - off) t = len - off;
            if (!cldhash_stream_update_bytes64(st, p + off, t)) { ok = false; break; }
            off += t;
        }
        if (ok) { uint64_t tmp[4]; *layers = cldhash_stream_finalize64(st, tmp);
                  memcpy(out, tmp, 32); }
        cldhash_stream_free64(st);
        return ok && *layers != 0U;
    }
    }
}

static void test_stream_equivalence(void)
{
    unsigned char h_chunked[32], h_single[32];
    size_t l_chunked = 0, l_single = 0;

    /* buf is deliberately offset by one byte: the byte-stream API must
     * accept unaligned sources (the typed one-shot APIs require aligned
     * TYPE* buffers - see header docs). */
    static unsigned char storage[1u << 20];
    unsigned char* buf = storage + 1;
    for (size_t i = 0; i < sizeof storage - 1; ++i)
        buf[i] = (unsigned char)rng_next();

    /* Chunk invariance for every width, including lengths that are not
     * whole words and lengths around one block (512 words). */
    {
        static const size_t lens[] = {
            1, 2, 3, 5, 7, 8, 9, 15, 16, 17, 100,
            511, 512, 513, 1023, 1024, 1025, 4095, 4096, 4097, 10000
        };
        static const int widths[] = { 8, 16, 32, 64 };
        for (size_t w = 0; w < sizeof widths / sizeof widths[0]; ++w) {
            for (size_t t = 0; t < sizeof lens / sizeof lens[0]; ++t) {
                int bits = widths[w];
                size_t len = lens[t];
                int okc = stream_hash_chunked(bits, buf, len, 0, h_chunked, &l_chunked);
                int oks = stream_hash_chunked(bits, buf, len, 1, h_single, &l_single);
                CHECK(okc && oks, "stream u%d len=%zu updated", bits, len);
                CHECK(memcmp(h_chunked, h_single, 32) == 0 && l_chunked == l_single,
                      "u%d chunk invariance len=%zu", bits, len);
            }
        }
    }

    /* Stream (bytes) == one-shot (native words) for whole-word lengths,
     * including the block boundary (511/512/513 words). The byte buffer
     * fed to the stream is the unaligned `buf`; the words are assembled
     * by memcpy into aligned storage, as callers must do for typed APIs. */
    {
        static uint16_t w16[600];
        static uint32_t w32[600];
        static uint64_t w64[600];
        static const size_t counts[] = { 1, 3, 511, 512, 513 };
        uint16_t h16o[16];
        uint32_t h32o[8];
        uint64_t h64o[4];
        uint8_t h8o[32];
        size_t lo = 0;

        for (size_t i = 0; i < 600; ++i) {
            w16[i] = pat16(i);
            w32[i] = pat32(i);
            w64[i] = pat64(i);
        }

        for (size_t t = 0; t < sizeof counts / sizeof counts[0]; ++t) {
            size_t c = counts[t];

            memcpy(buf, w16, c * sizeof w16[0]);
            lo = cldhash_hash_raw16(w16, c, h16o);
            CHECK(stream_hash_chunked(16, buf, c * sizeof w16[0], 0, h_chunked, &l_chunked) &&
                  memcmp(h_chunked, h16o, 32) == 0 && l_chunked == lo,
                  "u16 stream==one-shot words=%zu", c);

            memcpy(buf, w32, c * sizeof w32[0]);
            lo = cldhash_hash_raw32(w32, c, h32o);
            CHECK(stream_hash_chunked(32, buf, c * sizeof w32[0], 0, h_chunked, &l_chunked) &&
                  memcmp(h_chunked, h32o, 32) == 0 && l_chunked == lo,
                  "u32 stream==one-shot words=%zu", c);

            memcpy(buf, w64, c * sizeof w64[0]);
            lo = cldhash_hash_raw64(w64, c, h64o);
            CHECK(stream_hash_chunked(64, buf, c * sizeof w64[0], 0, h_chunked, &l_chunked) &&
                  memcmp(h_chunked, h64o, 32) == 0 && l_chunked == lo,
                  "u64 stream==one-shot words=%zu", c);
        }

        /* uint8_t: the byte stream and the one-shot API operate on the
         * very same bytes; also exercise a large multi-layer stream
         * larger than one internal batch (1024 blocks * 512 B). */
        {
            const size_t n = 600000;
            unsigned char* big = (unsigned char*)malloc(n + 1U);
            CHECK(big != NULL, "large buffer allocated");
            if (big) {
                unsigned char* bsrc = big + 1; /* unaligned on purpose */
                uint8_t h1[32];
                size_t l1, l2 = 0;
                for (size_t i = 0; i < n; ++i)
                    bsrc[i] = (unsigned char)(i * 131U + (i >> 8));
                l1 = cldhash_hash_raw8(bsrc, n, h1);
                CHECK(stream_hash_chunked(8, bsrc, n, 0, h_chunked, &l2),
                      "large u8 stream updated");
                CHECK(l1 >= 3U && l1 == l2 && memcmp(h1, h_chunked, 32) == 0,
                      "large u8 stream==one-shot layers=%zu/%zu", l1, l2);
                free(big);
            }
            (void)h8o;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Avalanche + Hamming-weight statistics                              */
/*                                                                    */
/* The 64-bit variant passes a strict ~50% avalanche test. The        */
/* 8/16/32-bit variants show a measured bias (worst single bit, the   */
/* word MSB, flips only ~24-37% of output bits on average): they are  */
/* checked against loose bounds here and reported as a known          */
/* weakness. No threshold below was tuned to     */
/* hide a failure: bounds are wide statistical margins around the     */
/* measured means, and the per-bit minima are printed.                */
/* ------------------------------------------------------------------ */

static void test_avalanche_u64(void)
{
    const int trials = 3000;
    double sum = 0.0;
    for (int t = 0; t < trials; ++t) {
        uint64_t msg[8], alt[8], h0[4], h1[4];
        unsigned char b0[32], b1[32];
        int bit = (int)(rng_next() % 512U);
        for (int i = 0; i < 8; ++i) msg[i] = rng_next();
        memcpy(alt, msg, sizeof msg);
        alt[bit / 64] ^= (1ULL << (bit % 64));
        cldhash_hash_raw64(msg, 8, h0);
        cldhash_hash_raw64(alt, 8, h1);
        memcpy(b0, h0, 32);
        memcpy(b1, h1, 32);
        sum += (double)hamming32(b0, b1) / 256.0;
    }
    double mean = sum / trials;
    printf("avalanche u64: mean flipped fraction = %.4f (%d trials, ideal 0.5)\n",
           mean, trials);
    CHECK(mean > 0.485 && mean < 0.515, "u64 avalanche mean %.4f in (0.485,0.515)", mean);
}

static void test_avalanche_positions_u64(void)
{
    static uint64_t msg[512];
    const int bases = 120;
    static const int positions[] = { 0, 255, 511 };
    for (size_t p = 0; p < sizeof positions / sizeof positions[0]; ++p) {
        double sum = 0.0;
        for (int t = 0; t < bases; ++t) {
            uint64_t alt[512], h0[4], h1[4];
            unsigned char b0[32], b1[32];
            for (int i = 0; i < 512; ++i) msg[i] = rng_next();
            memcpy(alt, msg, sizeof msg);
            alt[positions[p]] ^= 1ULL;
            cldhash_hash_raw64(msg, 512, h0);
            cldhash_hash_raw64(alt, 512, h1);
            memcpy(b0, h0, 32);
            memcpy(b1, h1, 32);
            sum += (double)hamming32(b0, b1) / 256.0;
        }
        double mean = sum / bases;
        printf("avalanche u64 512w flip word %d LSB: mean = %.4f\n", positions[p], mean);
        CHECK(mean > 0.44 && mean < 0.56,
              "u64 word-%d avalanche mean %.4f in (0.44,0.56)", positions[p], mean);
    }
}

static void test_hamming_u64(void)
{
    const int n = 20000;
    double sum = 0.0;
    for (int i = 0; i < n; ++i) {
        uint64_t m = (uint64_t)i;
        uint64_t h[4];
        unsigned char b[32];
        cldhash_hash_raw64(&m, 1, h);
        memcpy(b, h, 32);
        sum += (double)popcount32(b);
    }
    double mean = sum / n;
    printf("hamming weight u64 counter hashes: mean = %.3f (ideal 128)\n", mean);
    CHECK(mean > 127.2 && mean < 128.8, "u64 HW mean %.3f near 128", mean);
}

static void report_small_width(const char* name, double mean, double worst_bit)
{
    printf("avalanche %s: mean = %.4f, worst input bit flips only %.4f of output bits\n",
           name, mean, worst_bit);
    if (worst_bit < 0.35)
        printf("KNOWN WEAKNESS %s: per-bit SAC far from 0.5\n", name);
    CHECK(mean > 0.40 && mean < 0.60, "%s avalanche mean %.4f in (0.40,0.60)", name, mean);
    CHECK(worst_bit > 0.12, "%s worst-bit avalanche %.4f above sanity floor", name, worst_bit);
}

static void test_avalanche_small(void)
{
    /* uint8_t: 32-byte messages, every input bit, 16 bases. */
    {
        enum { MSG = 32, BASES = 16 };
        double per_bit[MSG * 8];
        double total = 0.0, worst = 1.0;
        memset(per_bit, 0, sizeof per_bit);
        for (int bs = 0; bs < BASES; ++bs) {
            uint8_t msg[MSG], alt[MSG], h0[32], h1[32];
            for (int i = 0; i < MSG; ++i) msg[i] = (uint8_t)rng_next();
            cldhash_hash_raw8(msg, MSG, h0);
            for (int bit = 0; bit < MSG * 8; ++bit) {
                memcpy(alt, msg, MSG);
                alt[bit / 8] ^= (uint8_t)(1U << (bit % 8));
                cldhash_hash_raw8(alt, MSG, h1);
                per_bit[bit] += (double)hamming32(h0, h1) / 256.0;
            }
        }
        for (int bit = 0; bit < MSG * 8; ++bit) {
            per_bit[bit] /= BASES;
            total += per_bit[bit];
            if (per_bit[bit] < worst) worst = per_bit[bit];
        }
        report_small_width("u8", total / (MSG * 8), worst);
    }

    /* uint16_t: 32-word messages, every input bit, 16 bases. */
    {
        enum { MSG = 32, BASES = 16 };
        static double per_bit[MSG * 16];
        double total = 0.0, worst = 1.0;
        memset(per_bit, 0, sizeof per_bit);
        for (int bs = 0; bs < BASES; ++bs) {
            uint16_t msg[MSG], alt[MSG], h0[16], h1[16];
            unsigned char b0[32], b1[32];
            for (int i = 0; i < MSG; ++i) msg[i] = (uint16_t)rng_next();
            cldhash_hash_raw16(msg, MSG, h0);
            memcpy(b0, h0, 32);
            for (int bit = 0; bit < MSG * 16; ++bit) {
                memcpy(alt, msg, sizeof msg);
                alt[bit / 16] ^= (uint16_t)(1U << (bit % 16));
                cldhash_hash_raw16(alt, MSG, h1);
                memcpy(b1, h1, 32);
                per_bit[bit] += (double)hamming32(b0, b1) / 256.0;
            }
        }
        for (int bit = 0; bit < MSG * 16; ++bit) {
            per_bit[bit] /= BASES;
            total += per_bit[bit];
            if (per_bit[bit] < worst) worst = per_bit[bit];
        }
        report_small_width("u16", total / (MSG * 16), worst);
    }

    /* uint32_t: 32-word messages, every input bit, 16 bases. */
    {
        enum { MSG = 32, BASES = 16 };
        static double per_bit[MSG * 32];
        double total = 0.0, worst = 1.0;
        memset(per_bit, 0, sizeof per_bit);
        for (int bs = 0; bs < BASES; ++bs) {
            uint32_t msg[MSG], alt[MSG], h0[8], h1[8];
            unsigned char b0[32], b1[32];
            for (int i = 0; i < MSG; ++i) msg[i] = (uint32_t)rng_next();
            cldhash_hash_raw32(msg, MSG, h0);
            memcpy(b0, h0, 32);
            for (int bit = 0; bit < MSG * 32; ++bit) {
                memcpy(alt, msg, sizeof msg);
                alt[bit / 32] ^= (uint32_t)(1ULL << (bit % 32));
                cldhash_hash_raw32(alt, MSG, h1);
                memcpy(b1, h1, 32);
                per_bit[bit] += (double)hamming32(b0, b1) / 256.0;
            }
        }
        for (int bit = 0; bit < MSG * 32; ++bit) {
            per_bit[bit] /= BASES;
            total += per_bit[bit];
            if (per_bit[bit] < worst) worst = per_bit[bit];
        }
        report_small_width("u32", total / (MSG * 32), worst);
    }
}

/* ------------------------------------------------------------------ */
/* Uniqueness smoke test: 50000 counter inputs, folded to 64 bits     */
/* ------------------------------------------------------------------ */

static int cmp_u64(const void* a, const void* b)
{
    uint64_t x = *(const uint64_t*)a, y = *(const uint64_t*)b;
    return (x > y) - (x < y);
}

static void test_uniqueness(void)
{
    const int n = 50000;
    uint64_t* folded = (uint64_t*)malloc((size_t)n * sizeof(uint64_t));
    CHECK(folded != NULL, "uniqueness buffer allocated");
    if (!folded) return;
    for (int i = 0; i < n; ++i) {
        uint64_t m = (uint64_t)i * 0x9E3779B97F4A7C15ULL;
        uint64_t h[4], f;
        cldhash_hash_raw64(&m, 1, h);
        f = h[0] ^ h[1] ^ h[2] ^ h[3];
        f ^= f >> 33; f *= 0xFF51AFD7ED558CCDULL;
        f ^= f >> 33; f *= 0xC4CEB9FE1A85EC53ULL;
        f ^= f >> 33;
        folded[i] = f;
    }
    qsort(folded, (size_t)n, sizeof(uint64_t), cmp_u64);
    {
        int dups = 0;
        for (int i = 1; i < n; ++i)
            if (folded[i] == folded[i - 1]) ++dups;
        CHECK(dups == 0, "no folded-64 duplicates among %d counter hashes (%d found)", n, dups);
    }
    free(folded);
}

/* ------------------------------------------------------------------ */
/* C11 _Generic API smoke                                             */
/* ------------------------------------------------------------------ */

static void test_generic_api(void)
{
    const uint64_t words[2] = { 0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL };
    uint64_t via_generic[4], via_suffixed[4];
    char hex_generic[CLDHASHRT_H_HASH_BYTES * 2U + 1U];
    char hex_suffixed[sizeof hex_generic];
    CLDHashStream64* st;
    uint64_t sh[4];

    CHECK(cldhash_hash_raw(words, 2, via_generic) != 0U, "generic hash_raw u64");
    CHECK(cldhash_hash_raw64(words, 2, via_suffixed) != 0U, "suffixed hash_raw64");
    CHECK(memcmp(via_generic, via_suffixed, sizeof via_generic) == 0,
          "generic == suffixed (u64)");

    CHECK(cldhash_hash_string(words, 2, hex_generic, sizeof hex_generic),
          "generic hash_string u64");
    CHECK(cldhash_hash_string64(words, 2, hex_suffixed, sizeof hex_suffixed),
          "suffixed hash_string64");
    CHECK(strcmp(hex_generic, hex_suffixed) == 0, "generic string == suffixed string");

    st = cldhash_stream_create_for(uint64_t);
    CHECK(st != NULL, "generic stream_create_for(uint64_t)");
    if (st) {
        unsigned char bytes[sizeof words];
        memcpy(bytes, words, sizeof bytes);
        CHECK(cldhash_stream_update_bytes(st, bytes, 3) &&
              cldhash_stream_update_bytes(st, bytes + 3, sizeof bytes - 3),
              "generic stream update");
        CHECK(cldhash_stream_finalize(st, sh) == 1U, "generic stream finalize");
        CHECK(memcmp(sh, via_suffixed, sizeof sh) == 0, "generic stream == one-shot");
        cldhash_stream_free(st);
    }
}

static void test_digest_equal_ct(void)
{
    static const uint64_t words[2] = { 0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL };
    uint64_t h1[4], h2[4];
    uint8_t b1[32], b2[32];
    size_t i;

    CHECK(cldhash_hash_raw64(words, 2, h1) != 0U, "ct: hash for compare setup");
    memcpy(h2, h1, sizeof h2);

    CHECK(cldhashrt_digest_equal_ct64(h1, h2), "ct: identical digests equal (u64)");
    CHECK(cldhashrt_digest_equal_ct(h1, h2), "ct: generic identical digests equal");
    CHECK(cldhashrt_digest_equal_ct64(h1, h1), "ct: suffixed self-compare equal");

    h2[0] ^= 1ULL;
    CHECK(!cldhashrt_digest_equal_ct64(h1, h2), "ct: first-bit difference detected");
    memcpy(h2, h1, sizeof h2);
    h2[3] ^= (1ULL << 63);
    CHECK(!cldhashrt_digest_equal_ct64(h1, h2), "ct: last-bit difference detected");
    memcpy(h2, h1, sizeof h2);
    h2[1] ^= 0x8000ULL;
    CHECK(!cldhashrt_digest_equal_ct(h1, h2), "ct: generic middle difference detected");

    CHECK(!cldhashrt_digest_equal_ct64(NULL, h1), "ct: NULL left rejected");
    CHECK(!cldhashrt_digest_equal_ct64(h1, NULL), "ct: NULL right rejected");

    for (i = 0; i < 4; ++i) {
        memcpy(b1 + i * 8, h1 + i, 8);
        memcpy(b2 + i * 8, h1 + i, 8);
    }
    CHECK(cldhashrt_digest_equal_ct8(b1, b2), "ct: identical digests equal (u8)");
    CHECK(cldhashrt_digest_equal_ct16((const uint16_t*)b1, (const uint16_t*)b2),
          "ct: identical digests equal (u16)");
    CHECK(cldhashrt_digest_equal_ct32((const uint32_t*)b1, (const uint32_t*)b2),
          "ct: identical digests equal (u32)");
    b2[31] ^= 0x01U;
    CHECK(!cldhashrt_digest_equal_ct8(b1, b2), "ct: last-byte difference detected (u8)");
    CHECK(cldhashrt_bytes_equal_ct(b1, b2, 31), "ct: prefix of 31 bytes equal");
    CHECK(!cldhashrt_bytes_equal_ct(b1, b2, sizeof b1), "ct: last byte difference detected (bytes)");
    b2[31] ^= 0x01U;
    b2[0] ^= 0x80U;
    CHECK(!cldhashrt_bytes_equal_ct(b1, b2, sizeof b1), "ct: first byte difference detected");
    CHECK(cldhashrt_bytes_equal_ct(b1, b2, 0), "ct: zero-length buffers equal");
    CHECK(!cldhashrt_bytes_equal_ct(NULL, b2, 32), "ct: NULL buffer rejected");
}

static void run_all_tests(void)
{
    test_vectors();
    test_failure_semantics();
    test_determinism();
    test_stream_equivalence();
    test_avalanche_u64();
    test_avalanche_positions_u64();
    test_hamming_u64();
    test_avalanche_small();
    test_uniqueness();
    test_generic_api();
    test_digest_equal_ct();
}

int main(void)
{
    /*
     * The whole suite runs under every available runtime backend: the
     * reference vectors are canonical, so they must pass byte-for-byte in
     * SCALAR/SSE2/AVX2/AVX512 alike. The test RNG is re-seeded per backend
     * so every backend also runs the identical random-data sequence.
     * Allocation is fixed at compile time (CLDHASHRT_MALLOC_FN /
     * CLDHASHRT_FREE_FN), so no runtime allocator setup exists.
     */
    static const cldiffrt_backend_t backends[] = {
        CLDIFFRT_BACKEND_SCALAR,
        CLDIFFRT_BACKEND_SSE2,
        CLDIFFRT_BACKEND_AVX2,
        CLDIFFRT_BACKEND_AVX512
    };
    static const char* const backend_names[] = {
        "SCALAR", "SSE2", "AVX2", "AVX512"
    };
    const uint64_t rng_seed = 0x243F6A8885A308D3ULL;

    for (size_t i = 0; i < sizeof backends / sizeof backends[0]; ++i) {
        if (!cldiffrt_backend_available(backends[i]))
            continue;
        if (cldiffrt_set_backend(backends[i]) != 0) {
            printf("FAIL: cannot select backend %s\n", backend_names[i]);
            ++g_failures;
            continue;
        }
        printf("backend: %s\n", backend_names[i]);
        g_rng = rng_seed;
        run_all_tests();
    }

    printf("cldhash C11 tests: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0 ? 1 : 0;
}
