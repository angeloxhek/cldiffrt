/*
 * cldhash test suite (C++17 / C++20).
 *
 * Exercises the templated API (cldhash_hash_raw<Ty>, cldhash_hash_string<Ty>,
 * CLDHashStream<Ty>, ...), cross-checks it against the suffixed C
 * functions, and repeats the key property checks of the C11 suite:
 * determinism, empty-input handling, byte-stream == one-shot equivalence
 * with irregular chunking from an unaligned source, and avalanche
 * statistics for the 64-bit variant. Reference vectors are checked in
 * all SIMD configurations (canonical 16 lanes).
 */
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(__STDC_HOSTED__) && __STDC_HOSTED__
#include <string>
#define CPP_TEST_HAVE_STD_STRING 1
#else
#define CPP_TEST_HAVE_STD_STRING 0
#endif

#include "cldhashrt.h"
#include "cldiffrt.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond, ...) do { \
        ++g_checks; \
        if (!(cond)) { \
            ++g_failures; \
            std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            std::printf(__VA_ARGS__); \
            std::printf("\n"); \
        } \
    } while (0)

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

static unsigned hamming32(const unsigned char* a, const unsigned char* b)
{
    unsigned n = 0;
    for (int i = 0; i < 32; ++i) {
        unsigned d = (unsigned)(a[i] ^ b[i]);
        while (d) { n += d & 1U; d >>= 1; }
    }
    return n;
}

static uint32_t pat32(size_t i) { return (uint32_t)i * 2654435761u + 97u; }

static void test_vectors()
{
    static const uint64_t four[4] = {
        0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL,
        0x0F1E2D3C4B5A6978ULL, 0x8796A5B4C3D2E1F0ULL
    };
    static const uint64_t zero64[1] = { 0 };
    uint64_t h[4];
    char hexbuf[CLDHASHRT_H_HASH_BYTES * 2U + 1U];

    CHECK(cldhash_hash_raw<uint64_t>(four, 4, h) == 1U, "cpp u64 4w layers==1");
    CHECK(cldhash_hash_string64(four, 4, hexbuf, sizeof hexbuf) &&
          std::strcmp(hexbuf,
              "c319126da803d5e9cf5d5b5aee9996fb704f2db58f3c43b109fcf861fe80ea6f") == 0,
          "cpp u64 4w vector (suffixed string API): %s", hexbuf);
    CHECK(cldhash_hash_string64(zero64, 1, hexbuf, sizeof hexbuf) &&
          std::strcmp(hexbuf,
              "7b0cd924513de93a7109f100b8502a805368244045affc8039715d2335f5d8ce") == 0,
          "cpp u64 [0] vector: %s", hexbuf);

    /* uint8_t bytes through the template (reinterpreted as uint8_t). */
    CHECK(cldhash_hash_string8((const uint8_t*)"abc", 3, hexbuf, sizeof hexbuf) &&
          std::strcmp(hexbuf,
              "bbfaf0cf2e216aed3f47f3033fde2ba3a33af64d6fc5e73a3a18e75c18901809") == 0,
          "cpp u8 abc vector: %s", hexbuf);

#if CPP_TEST_HAVE_STD_STRING
    {
        const std::string hex = cldhash_hash_string<uint64_t>(four, 4);
        CHECK(hex == "c319126da803d5e9cf5d5b5aee9996fb704f2db58f3c43b109fcf861fe80ea6f",
              "cpp std::string u64 4w vector: %s", hex.c_str());
        const std::string full = cldhash_hash_fullstring<uint64_t>(four, 4);
        CHECK(full == "CLDH1/64/1/c319126da803d5e9cf5d5b5aee9996fb704f2db58f3c43b109fcf861fe80ea6f",
              "cpp fullstring u64 4w: %s", full.c_str());
        const std::string hex8 = cldhash_hash_string<uint8_t>(
            reinterpret_cast<const uint8_t*>("abc"), 3);
        CHECK(hex8 == "bbfaf0cf2e216aed3f47f3033fde2ba3a33af64d6fc5e73a3a18e75c18901809",
              "cpp std::string u8 abc vector: %s", hex8.c_str());
    }
#endif

    /* struct form through the template alias */
    {
        CLDHashResult<uint64_t> res;
        CHECK(cldhash_hash_struct<uint64_t>(four, 4, &res), "cpp struct ok");
        CHECK(res.magic == CLDHASHRT_H_MAGIC && res.version == 1U &&
              res.bits == 64U && res.layers == 1U, "cpp struct fields");
        CHECK(std::memcmp(res.hash, h, CLDHASHRT_H_HASH_BYTES) == 0,
              "cpp struct hash == template raw hash");
    }
}

static void test_template_vs_suffixed_and_stream()
{
    static uint32_t w32[600];
    for (size_t i = 0; i < 600; ++i) w32[i] = pat32(i);

    const size_t counts[] = { 1, 3, 512, 513 };
    for (size_t t = 0; t < sizeof counts / sizeof counts[0]; ++t) {
        const size_t c = counts[t];
        uint32_t ht[8], hs[8];
        const size_t lt = cldhash_hash_raw<uint32_t>(w32, c, ht);
        const size_t ls = cldhash_hash_raw32(w32, c, hs);
        CHECK(lt != 0U && lt == ls &&
              std::memcmp(ht, hs, CLDHASHRT_H_HASH_BYTES) == 0,
              "cpp template == suffixed u32 words=%zu", c);
    }

    /* Byte stream (unaligned source, irregular chunks) == one-shot. */
    {
        static unsigned char storage[8192];
        unsigned char* buf = storage + 1;
        CLDHashStream<uint32_t>* st = cldhash_stream_create<uint32_t>();
        uint32_t hs[8], ho[8];
        const size_t bytes = 513U * sizeof(uint32_t);
        size_t off = 0, step = 1;
        size_t ls_stream = 0, ls_one = 0;
        CHECK(st != nullptr, "cpp stream create");
        if (!st) return;
        std::memcpy(buf, w32, bytes);
        while (off < bytes) {
            size_t take = step < bytes - off ? step : bytes - off;
            CHECK(cldhash_stream_update_bytes<uint32_t>(st, buf + off, take),
                  "cpp stream update");
            off += take;
            step = step * 3U + 1U;
            if (step > 4096U) step = 1U;
        }
        ls_stream = cldhash_stream_finalize<uint32_t>(st, hs);
        cldhash_stream_free<uint32_t>(st);
        ls_one = cldhash_hash_raw32(w32, 513, ho);
        CHECK(ls_stream == ls_one &&
              std::memcmp(hs, ho, CLDHASHRT_H_HASH_BYTES) == 0,
              "cpp stream == one-shot u32 513w (layers %zu/%zu)", ls_stream, ls_one);
    }

    /* uint64_t template stream vs suffixed stream on the same bytes. */
    {
        uint64_t words[5];
        unsigned char bytes[sizeof words];
        uint64_t ht[4], hs[4];
        CLDHashStream<uint64_t>* stt = cldhash_stream_create<uint64_t>();
        CLDHashStream64* sts = cldhash_stream_create64();
        CHECK(stt != nullptr && sts != nullptr, "cpp u64 streams created");
        if (!stt || !sts) return;
        for (size_t i = 0; i < 5; ++i) words[i] = rng_next();
        std::memcpy(bytes, words, sizeof bytes);
        CHECK(cldhash_stream_update_bytes<uint64_t>(stt, bytes, 7) &&
              cldhash_stream_update_bytes<uint64_t>(stt, bytes + 7, sizeof bytes - 7),
              "cpp u64 template stream updates");
        CHECK(cldhash_stream_update_bytes64(sts, bytes, sizeof bytes),
              "cpp u64 suffixed stream update");
        CHECK(cldhash_stream_finalize<uint64_t>(stt, ht) == 1U, "cpp u64 template finalize");
        CHECK(cldhash_stream_finalize64(sts, hs) == 1U, "cpp u64 suffixed finalize");
        CHECK(std::memcmp(ht, hs, sizeof ht) == 0, "cpp u64 template stream == suffixed stream");
        cldhash_stream_free<uint64_t>(stt);
        cldhash_stream_free64(sts);
    }
}

static void test_failure_and_determinism()
{
    uint64_t h1[4], h2[4];
    const uint64_t words[2] = { 0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL };

    CHECK(cldhash_hash_raw<uint64_t>(nullptr, 0, h1) == 0U, "cpp NULL+0 raw fails");
    CHECK(cldhash_hash_raw<uint64_t>(words, 0, h1) == 1U, "cpp empty raw ok (layers==1)");
    CHECK(cldhash_hash_raw<uint64_t>(words, 2, nullptr) == 0U, "cpp NULL out fails");
#if CPP_TEST_HAVE_STD_STRING
    CHECK(cldhash_hash_string<uint64_t>(nullptr, 0).empty(), "cpp NULL string is empty");
    CHECK(cldhash_hash_fullstring<uint64_t>(words, 0).size() == 75U, "cpp empty fullstring has 64 hex chars");
#endif

    CHECK(cldhash_hash_raw<uint64_t>(words, 2, h1) != 0U, "cpp det #1");
    CHECK(cldhash_hash_raw<uint64_t>(words, 2, h2) != 0U, "cpp det #2");
    CHECK(std::memcmp(h1, h2, sizeof h1) == 0, "cpp deterministic");

    /* Empty stream finalize hashes the empty message; double finalize idempotent. */
    {
        CLDHashStream<uint64_t>* st = cldhash_stream_create<uint64_t>();
        CHECK(st != nullptr, "cpp empty stream created");
        if (!st) return;
        CHECK(cldhash_stream_finalize<uint64_t>(st, h1) == 1U, "cpp empty stream ok (layers==1)");
        CHECK(!cldhash_stream_update_bytes<uint64_t>(st, words, sizeof words),
              "cpp update after empty finalize rejected");
        cldhash_stream_free<uint64_t>(st);
        st = cldhash_stream_create<uint64_t>();
        CHECK(st != nullptr, "cpp stream recreated");
        if (!st) return;
        CHECK(cldhash_stream_update_bytes<uint64_t>(st, words, sizeof words), "cpp stream update");
        CHECK(cldhash_stream_finalize<uint64_t>(st, h1) == 1U, "cpp stream finalize");
        CHECK(cldhash_stream_finalize<uint64_t>(st, h2) == 1U &&
              std::memcmp(h1, h2, sizeof h1) == 0, "cpp double finalize idempotent");
        CHECK(!cldhash_stream_update_bytes<uint64_t>(st, words, sizeof words),
              "cpp update after finalize rejected");
        cldhash_stream_free<uint64_t>(st);
    }
}

static void test_avalanche_u64()
{
    const int trials = 1500;
    double sum = 0.0;
    for (int t = 0; t < trials; ++t) {
        uint64_t msg[8], alt[8], h0[4], h1[4];
        unsigned char b0[32], b1[32];
        const int bit = (int)(rng_next() % 512U);
        for (int i = 0; i < 8; ++i) msg[i] = rng_next();
        std::memcpy(alt, msg, sizeof msg);
        alt[bit / 64] ^= (1ULL << (bit % 64));
        cldhash_hash_raw<uint64_t>(msg, 8, h0);
        cldhash_hash_raw<uint64_t>(alt, 8, h1);
        std::memcpy(b0, h0, 32);
        std::memcpy(b1, h1, 32);
        sum += (double)hamming32(b0, b1) / 256.0;
    }
    const double mean = sum / trials;
    std::printf("avalanche u64 (cpp): mean flipped fraction = %.4f (%d trials)\n", mean, trials);
    CHECK(mean > 0.48 && mean < 0.52, "cpp u64 avalanche mean %.4f in (0.48,0.52)", mean);
}

static void test_digest_equal_ct()
{
    const uint64_t words[2] = { 0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL };
    uint64_t h1[4], h2[4];
    unsigned char bb[32];

    CHECK(cldhash_hash_raw<uint64_t>(words, 2, h1) != 0U, "cpp ct: hash for compare setup");
    std::memcpy(h2, h1, sizeof h2);

    CHECK(cldhashrt_digest_equal_ct<uint64_t>(h1, h2), "cpp ct: identical digests equal");
    CHECK(cldhashrt_digest_equal_ct<uint64_t>(h1, h1), "cpp ct: self-compare equal");

    h2[0] ^= 1ULL;
    CHECK(!cldhashrt_digest_equal_ct<uint64_t>(h1, h2), "cpp ct: first-bit difference detected");
    std::memcpy(h2, h1, sizeof h2);
    h2[3] ^= (1ULL << 63);
    CHECK(!cldhashrt_digest_equal_ct<uint64_t>(h1, h2), "cpp ct: last-bit difference detected");

    CHECK(!cldhashrt_digest_equal_ct<uint64_t>(nullptr, h1), "cpp ct: NULL left rejected");
    CHECK(!cldhashrt_digest_equal_ct<uint64_t>(h1, nullptr), "cpp ct: NULL right rejected");

    CHECK(cldhashrt_digest_equal_ct64(h1, h1), "cpp ct: suffixed self-compare equal");
    CHECK(cldhashrt_bytes_equal_ct(h1, h1, sizeof h1), "cpp ct: identical buffers equal");
    CHECK(!cldhashrt_bytes_equal_ct(h1, h2, sizeof h1), "cpp ct: differing buffers detected");

    std::memcpy(bb, h1, sizeof bb);
    CHECK(cldhashrt_digest_equal_ct<unsigned char>(bb, bb), "cpp ct: u8 template equal");
    CHECK(cldhashrt_digest_equal_ct<uint32_t>(
              reinterpret_cast<const uint32_t*>(h1),
              reinterpret_cast<const uint32_t*>(h1)),
          "cpp ct: u32 template equal");
}

static void run_all_tests()
{
    test_vectors();
    test_template_vs_suffixed_and_stream();
    test_failure_and_determinism();
    test_avalanche_u64();
    test_digest_equal_ct();
}

int main()
{
    /*
     * The whole suite runs under every available runtime backend: the
     * reference vectors are canonical, so they must pass byte-for-byte in
     * SCALAR/SSE2/AVX2/AVX512 alike. The test RNG is re-seeded per backend
     * so every backend also runs the identical random-data sequence.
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
            std::printf("FAIL: cannot select backend %s\n", backend_names[i]);
            ++g_failures;
            continue;
        }
        std::printf("backend: %s\n", backend_names[i]);
        g_rng = rng_seed;
        run_all_tests();
    }

    std::printf("cldhash C++ tests: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0 ? 1 : 0;
}
