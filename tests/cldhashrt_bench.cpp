/*
 * CLDiffRT benchmark - cldhashrt throughput (widths x sizes x backends).
 *
 * Purpose:
 *   Measures the hash-family throughput of the runtime-dispatched library for
 *   every word width (u8 / u16 / u32 / u64) and every input size class:
 *     - short   64 B    (one-shot, cache-resident, call-overhead bound),
 *     - medium  4 KiB   (one-shot, one page, L1/L2 resident),
 *     - stream  1 MiB   (one-shot AND incremental cldhash_stream API),
 *     - stream  16 MiB  (one-shot AND incremental cldhash_stream API).
 *
 *   Every measurement is repeated for each backend the CPU can actually
 *   execute (SCALAR -> SSE2 -> AVX2 -> AVX512, detected in the TEST - the
 *   library itself never probes the processor), reports MB/s and GB/s, and
 *   records the 256-bit digest as a control sum so that the run proves
 *   byte-identical results across backends at the same time as it measures
 *   speed.
 *
 * Role in the cldiffrt test suite:
 *   Benchmark target only (CMake target `cldhashrt_bench`), NOT registered
 *   with CTest: it never gates a build. Its output is what
 *   test_results/run_1_linux_kvm/ and the README throughput tables are
 *   produced from. The correctness gate lives in
 *   tests/cldiff_backend_equiv_test.cpp (`backend_equivalence` in CTest).
 *
 * Requirements:
 *   - C++17, links against the cldiffrt/cldhashrt library units.
 *   - CPU feature detection: tests/test_backend_probe.h (test side only).
 *
 * Usage:
 *   cldhashrt_bench [budget_ms] [seed]
 *     budget_ms - minimum wall-clock time per measurement (default 150 ms),
 *     seed      - input-buffer seed (default 0xC1D0FF20C0FFEE11).
 *
 * Compatibility:
 *   - C++ only; no assembly, no CPUID in the library.
 */

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cerrno>
#include <climits>
#include <array>
#include <string>
#include <vector>
#include <chrono>
#include <atomic>
#include <algorithm>

#include "cldiffrt.h"
#include "cldhashrt.h"
#include "test_backend_probe.h"

/*
 * Compiler barrier without a single line of assembly (see cldiff_bench.cpp):
 * a sequentially consistent fence keeps the benchmark's sink alive.
 */
#define CLDHASHRT_BENCH_BARRIER() \
    std::atomic_thread_fence(std::memory_order_seq_cst)

/* ------------------------------------------------------------------------- */
/* Width abstraction: one row per element width, dispatching to the C API.   */
/* ------------------------------------------------------------------------- */

struct WidthOps {
    const char* name;
    size_t elem_size;
    size_t (*hash_raw)(const void* data, size_t count, void* out);
    void* (*stream_create)(void);
    bool (*stream_update)(void* st, const void* data, size_t byte_len);
    size_t (*stream_finalize)(void* st, void* out);
    void (*stream_free)(void* st);
};

/* The C API takes the 32-byte result as an array typedef; C++ cannot cast a
 * pointer to an array type, so the digest buffer is bound through an array
 * reference instead (the buffer is 64-byte aligned, see BenchResult). */
#define CLDHASHRT_BENCH_RESULT(SFX, out)                                      \
    (*reinterpret_cast<CLDHashBlockResult##SFX*>(out))

#define CLDHASHRT_BENCH_DEFINE_OPS(SFX, TYPE)                                 \
    static size_t bench_hash_##SFX(const void* data, size_t count, void* out) \
    {                                                                         \
        return cldhash_hash_raw##SFX((const TYPE*)data, count,                \
            CLDHASHRT_BENCH_RESULT(SFX, out));                                \
    }                                                                         \
    static void* bench_stream_create_##SFX(void)                              \
    {                                                                         \
        return (void*)cldhash_stream_create##SFX();                           \
    }                                                                         \
    static bool bench_stream_update_##SFX(void* st, const void* data,         \
        size_t byte_len)                                                      \
    {                                                                         \
        return cldhash_stream_update_bytes##SFX((CLDHashStream##SFX*)st,      \
            (const TYPE*)data, byte_len);                                     \
    }                                                                         \
    static size_t bench_stream_finalize_##SFX(void* st, void* out)            \
    {                                                                         \
        return cldhash_stream_finalize##SFX((CLDHashStream##SFX*)st,          \
            CLDHASHRT_BENCH_RESULT(SFX, out));                                \
    }                                                                         \
    static void bench_stream_free_##SFX(void* st)                             \
    {                                                                         \
        cldhash_stream_free##SFX((CLDHashStream##SFX*)st);                    \
    }

CLDHASHRT_BENCH_DEFINE_OPS(8, uint8_t)
CLDHASHRT_BENCH_DEFINE_OPS(16, uint16_t)
CLDHASHRT_BENCH_DEFINE_OPS(32, uint32_t)
CLDHASHRT_BENCH_DEFINE_OPS(64, uint64_t)

#undef CLDHASHRT_BENCH_DEFINE_OPS

static const WidthOps kWidths[] = {
    { "u8",  1, bench_hash_8,  bench_stream_create_8,  bench_stream_update_8,
      bench_stream_finalize_8,  bench_stream_free_8 },
    { "u16", 2, bench_hash_16, bench_stream_create_16, bench_stream_update_16,
      bench_stream_finalize_16, bench_stream_free_16 },
    { "u32", 4, bench_hash_32, bench_stream_create_32, bench_stream_update_32,
      bench_stream_finalize_32, bench_stream_free_32 },
    { "u64", 8, bench_hash_64, bench_stream_create_64, bench_stream_update_64,
      bench_stream_finalize_64, bench_stream_free_64 },
};

/* ------------------------------------------------------------------------- */
/* Size classes and modes                                                    */
/* ------------------------------------------------------------------------- */

struct SizeCase {
    const char* label;   /* human-readable size */
    size_t bytes;        /* input length in bytes */
    bool with_stream;    /* also measure the incremental stream API */
};

static const SizeCase kSizes[] = {
    { "64 B",   64u,             false },
    { "4 KiB",  4u * 1024u,      false },
    { "1 MiB",  1u << 20,        true  },
    { "16 MiB", 16u << 20,       true  },
};

enum class Mode { Raw = 0, Stream = 1 };

static const char* mode_name(Mode m)
{
    return m == Mode::Raw ? "raw" : "stream";
}

/* Streaming chunk: 64 KiB keeps the update path cache-friendly while still
 * exercising the batch/upper-layer machinery of the stream implementation. */
static const size_t kStreamChunkBytes = 64u * 1024u;

/* ------------------------------------------------------------------------- */
/* Measurement engine                                                        */
/* ------------------------------------------------------------------------- */

using bench_clock = std::chrono::steady_clock;

static double seconds_since(bench_clock::time_point t0)
{
    return std::chrono::duration<double>(bench_clock::now() - t0).count();
}

struct BenchResult {
    double seconds = 0.0;
    uint64_t iterations = 0;
    uint64_t bytes = 0;
    size_t layers = 0;
    uint64_t sink = 0;
    alignas(64) unsigned char digest[32] = {};
};

/*
 * Runs `step` (which hashes one input of `bytes_per_call` bytes) until the
 * requested wall-clock budget is exhausted. The inner batch size is
 * auto-calibrated so that the clock is read a few times per millisecond -
 * short inputs (64 B) would otherwise be dominated by the timing calls.
 */
template <class Step>
static BenchResult run_timed(Step&& step, size_t bytes_per_call, int budget_ms)
{
    BenchResult r;
    size_t layers = 0;
    uint64_t sink = 0;
    uint64_t batch = 1;

    /* Calibration pass: grow the batch until one batch takes >= ~2 ms. */
    for (;;) {
        bench_clock::time_point t0 = bench_clock::now();
        for (uint64_t i = 0; i < batch; ++i) {
            layers = step(r.digest);
            sink ^= r.digest[0];
        }
        const double dt = seconds_since(t0);
        if (dt >= 0.002 || batch >= (1ull << 34))
            break;
        const double factor = 0.0025 / (dt > 1e-9 ? dt : 1e-9);
        uint64_t next = static_cast<uint64_t>(static_cast<double>(batch) *
            (factor > 1.0 ? factor : 1.0)) + 1u;
        if (next <= batch)
            next = batch + 1u;
        batch = next;
    }

    /* Timed pass: same batch size, repeated until the budget is spent. */
    const double budget = static_cast<double>(budget_ms) / 1000.0;
    bench_clock::time_point t0 = bench_clock::now();
    double elapsed = 0.0;
    uint64_t iters = 0;
    do {
        for (uint64_t i = 0; i < batch; ++i) {
            layers = step(r.digest);
            sink ^= r.digest[0];
        }
        CLDHASHRT_BENCH_BARRIER();
        iters += batch;
        elapsed = seconds_since(t0);
    } while (elapsed < budget);

    r.seconds = elapsed;
    r.iterations = iters;
    r.bytes = static_cast<uint64_t>(bytes_per_call) * iters;
    r.layers = layers;
    r.sink = sink;
    return r;
}

/* ------------------------------------------------------------------------- */
/* Digest helpers                                                            */
/* ------------------------------------------------------------------------- */

using Digest = std::array<unsigned char, 32>;

static Digest digest_of(const BenchResult& r)
{
    Digest d{};
    std::memcpy(d.data(), r.digest, d.size());
    return d;
}

static std::string digest_hex(const Digest& d, size_t n = 8)
{
    static const char* kHex = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n && i < d.size(); ++i) {
        s.push_back(kHex[d[i] >> 4]);
        s.push_back(kHex[d[i] & 0x0Fu]);
    }
    return s;
}

/* ------------------------------------------------------------------------- */
/* Input buffer                                                              */
/* ------------------------------------------------------------------------- */

static std::vector<unsigned char> make_buffer(size_t bytes, uint64_t seed)
{
    std::vector<unsigned char> buf(bytes);
    uint64_t x = seed ? seed : 0x9E3779B97F4A7C15ull;
    uint64_t acc = 0;

    for (size_t i = 0; i < bytes; ++i) {
        if ((i & 7u) == 0u) {
            x ^= x >> 12;
            x ^= x << 25;
            x ^= x >> 27;
            acc = x * 0x2545F4914F6CDD1Dull;
        }
        buf[i] = static_cast<unsigned char>((acc >> ((i & 7u) * 8u)) & 0xFFu);
    }
    return buf;
}

/* ------------------------------------------------------------------------- */
/* One measurement                                                           */
/* ------------------------------------------------------------------------- */

struct Row {
    int backend;       /* index into the backend list */
    size_t width;      /* index into kWidths            */
    size_t size;       /* index into kSizes             */
    Mode mode;
    BenchResult result;
    Digest digest;
    bool digest_ok;
};

static BenchResult measure_raw(const WidthOps& w, const unsigned char* buf,
    size_t bytes, int budget_ms)
{
    const size_t count = bytes / w.elem_size;
    BenchResult r = run_timed(
        [&](unsigned char* out) { return w.hash_raw(buf, count, out); },
        bytes, budget_ms);
    return r;
}

static BenchResult measure_stream(const WidthOps& w, const unsigned char* buf,
    size_t bytes, int budget_ms)
{
    const size_t elem = w.elem_size;
    const size_t chunk = (kStreamChunkBytes / elem) * elem; /* whole elements */

    BenchResult r = run_timed(
        [&](unsigned char* out) -> size_t {
            void* st = w.stream_create();
            if (!st)
                return 0;
            size_t off = 0;
            while (off < bytes) {
                size_t take = bytes - off;
                if (take > chunk)
                    take = chunk;
                if (!w.stream_update(st, buf + off, take)) {
                    w.stream_free(st);
                    return 0;
                }
                off += take;
            }
            const size_t layers = w.stream_finalize(st, out);
            w.stream_free(st);
            return layers;
        },
        bytes, budget_ms);
    return r;
}

/* ------------------------------------------------------------------------- */
/* CLI helpers                                                               */
/* ------------------------------------------------------------------------- */

static bool parse_int_arg(const char* s, int& out)
{
    if (!s || *s == '\0')
        return false;
    errno = 0;
    char* end = nullptr;
    const long v = std::strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v <= 0 || v > 600000)
        return false;
    out = static_cast<int>(v);
    return true;
}

static bool parse_u64_arg(const char* s, uint64_t& out)
{
    if (!s || *s == '\0')
        return false;
    errno = 0;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s, &end, 0);
    if (errno != 0 || end == s || *end != '\0')
        return false;
    out = static_cast<uint64_t>(v);
    return true;
}

/* ------------------------------------------------------------------------- */
/* main                                                                      */
/* ------------------------------------------------------------------------- */

int main(int argc, char* argv[])
{
    int budget_ms = 150;
    uint64_t seed = 0xC1D0FF20C0FFEE11ull;

    if ((argc >= 2 && !parse_int_arg(argv[1], budget_ms)) ||
        (argc >= 3 && !parse_u64_arg(argv[2], seed))) {
        std::fprintf(stderr,
            "usage: cldhashrt_bench [budget_ms > 0] [seed]\n");
        return 1;
    }

    /* --- backends the CPU can really execute (test-side detection) ------- */
    const cldiffrt_backend_t all_backends[] = {
        CLDIFFRT_BACKEND_SCALAR, CLDIFFRT_BACKEND_SSE2,
        CLDIFFRT_BACKEND_AVX2,   CLDIFFRT_BACKEND_AVX512,
    };
    std::vector<cldiffrt_backend_t> backends;

    for (cldiffrt_backend_t be : all_backends) {
        if (cldiffrt_test_backend_usable(be) && cldiffrt_set_backend(be) == 0)
            backends.push_back(be);
    }
    if (backends.empty()) {
        std::fprintf(stderr, "error: no usable backend\n");
        return 2;
    }
    (void)cldiffrt_set_backend(CLDIFFRT_BACKEND_SCALAR);

    /* --- input buffer (largest size class) ------------------------------- */
    size_t max_bytes = 0;
    for (const SizeCase& s : kSizes)
        max_bytes = std::max(max_bytes, s.bytes);
    const std::vector<unsigned char> buffer = make_buffer(max_bytes, seed);

    std::printf("=== cldhashrt throughput benchmark ===\n");
    std::printf("budget: %d ms per measurement | seed: 0x%016llx\n", budget_ms,
        static_cast<unsigned long long>(seed));
    std::printf("MB = 10^6 bytes, GB = 10^9 bytes (input bytes hashed)\n");
    std::printf("backends:");
    for (cldiffrt_backend_t be : backends)
        std::printf(" %s", cldiffrt_backend_name(be));
    std::printf("\n");

    std::vector<Row> rows;
    rows.reserve(backends.size() * 4 * 6);

    /* --- measurement sweep ---------------------------------------------- */
    for (size_t bi = 0; bi < backends.size(); ++bi) {
        const cldiffrt_backend_t be = backends[bi];
        if (cldiffrt_set_backend(be) != 0) {
            std::fprintf(stderr, "error: cannot activate backend %s\n",
                cldiffrt_backend_name(be));
            return 3;
        }

        std::printf("\n--- backend: %s -----------------------------------------\n",
            cldiffrt_backend_name(be));
        std::printf("%-5s %-8s %-7s %12s %11s %10s %-16s %s\n",
            "width", "size", "mode", "iterations", "MB/s", "GB/s", "digest[0:8]", "layers");

        for (size_t wi = 0; wi < sizeof(kWidths) / sizeof(kWidths[0]); ++wi) {
            const WidthOps& w = kWidths[wi];
            for (size_t si = 0; si < sizeof(kSizes) / sizeof(kSizes[0]); ++si) {
                const SizeCase& sc = kSizes[si];
                for (int m = 0; m < 2; ++m) {
                    const Mode mode = static_cast<Mode>(m);
                    if (mode == Mode::Stream && !sc.with_stream)
                        continue;

                    const BenchResult r = (mode == Mode::Raw)
                        ? measure_raw(w, buffer.data(), sc.bytes, budget_ms)
                        : measure_stream(w, buffer.data(), sc.bytes, budget_ms);
                    if (r.iterations == 0 || r.seconds <= 0.0) {
                        std::fprintf(stderr,
                            "error: measurement failed (backend %s, %s, %s, %s)\n",
                            cldiffrt_backend_name(be), w.name, sc.label,
                            mode_name(mode));
                        return 4;
                    }

                    Row row{};
                    row.backend = static_cast<int>(bi);
                    row.width = wi;
                    row.size = si;
                    row.mode = mode;
                    row.result = r;
                    row.digest = digest_of(r);
                    row.digest_ok = false;
                    rows.push_back(row);

                    const double mb_s = static_cast<double>(r.bytes) / 1e6 / r.seconds;
                    const double gb_s = static_cast<double>(r.bytes) / 1e9 / r.seconds;
                    std::printf("%-5s %-8s %-7s %12llu %11.1f %10.3f %-16s %llu\n",
                        w.name, sc.label, mode_name(mode),
                        static_cast<unsigned long long>(r.iterations),
                        mb_s, gb_s,
                        digest_hex(row.digest, 8).c_str(),
                        static_cast<unsigned long long>(r.layers));
                }
            }
        }
    }

    /* --- cross-backend digest equivalence -------------------------------- */
    std::printf("\n--- digest compatibility (control sum) -----------------------------\n");
    std::printf("%-5s %-8s %-7s %s\n", "width", "size", "mode", "result");

    bool all_identical = true;
    for (size_t wi = 0; wi < sizeof(kWidths) / sizeof(kWidths[0]); ++wi) {
        for (size_t si = 0; si < sizeof(kSizes) / sizeof(kSizes[0]); ++si) {
            for (int m = 0; m < 2; ++m) {
                const Mode mode = static_cast<Mode>(m);
                if (mode == Mode::Stream && !kSizes[si].with_stream)
                    continue;

                Digest ref{};
                bool first = true;
                bool same = true;
                for (Row& row : rows) {
                    if (row.width != wi || row.size != si || row.mode != mode)
                        continue;
                    if (first) {
                        ref = row.digest;
                        first = false;
                    }
                    row.digest_ok = std::memcmp(ref.data(), row.digest.data(),
                        ref.size()) == 0;
                    same = same && row.digest_ok;
                }
                all_identical = all_identical && same;
                std::printf("%-5s %-8s %-7s %s %s\n",
                    kWidths[wi].name, kSizes[si].label, mode_name(mode),
                    same ? "identical" : "MISMATCH",
                    digest_hex(ref, 8).c_str());
            }
        }
    }

    /* --- markdown summary (the table pasted into README / test_results) -- */
    std::printf("\n--- MARKDOWN SUMMARY: GB/s by backend ------------------------------\n\n");
    std::printf("| width | size | mode |");
    for (cldiffrt_backend_t be : backends)
        std::printf(" %s GB/s |", cldiffrt_backend_name(be));
    std::printf("\n| :--- | :--- | :--- |");
    for (size_t i = 0; i < backends.size(); ++i)
        std::printf(" ---: |");
    std::printf("\n");

    for (size_t wi = 0; wi < sizeof(kWidths) / sizeof(kWidths[0]); ++wi) {
        for (size_t si = 0; si < sizeof(kSizes) / sizeof(kSizes[0]); ++si) {
            for (int m = 0; m < 2; ++m) {
                const Mode mode = static_cast<Mode>(m);
                if (mode == Mode::Stream && !kSizes[si].with_stream)
                    continue;
                std::printf("| %s | %s | %s |", kWidths[wi].name,
                    kSizes[si].label, mode_name(mode));
                for (size_t bi = 0; bi < backends.size(); ++bi) {
                    double gb_s = 0.0;
                    bool found = false;
                    for (const Row& row : rows) {
                        if (row.backend == static_cast<int>(bi) &&
                            row.width == wi && row.size == si &&
                            row.mode == mode) {
                            gb_s = static_cast<double>(row.result.bytes) / 1e9 /
                                row.result.seconds;
                            found = true;
                            break;
                        }
                    }
                    if (found)
                        std::printf(" %.3f |", gb_s);
                    else
                        std::printf(" - |");
                }
                std::printf("\n");
            }
        }
    }

    /* --- markdown summary: MB/s for the short/medium classes ------------- */
    std::printf("\n--- MARKDOWN SUMMARY: MB/s (short & medium, one-shot) --------------\n\n");
    std::printf("| width | size | mode |");
    for (cldiffrt_backend_t be : backends)
        std::printf(" %s MB/s |", cldiffrt_backend_name(be));
    std::printf("\n| :--- | :--- | :--- |");
    for (size_t i = 0; i < backends.size(); ++i)
        std::printf(" ---: |");
    std::printf("\n");
    for (size_t wi = 0; wi < sizeof(kWidths) / sizeof(kWidths[0]); ++wi) {
        for (size_t si = 0; si < sizeof(kSizes) / sizeof(kSizes[0]); ++si) {
            if (kSizes[si].with_stream)
                continue;
            std::printf("| %s | %s | raw |", kWidths[wi].name, kSizes[si].label);
            for (size_t bi = 0; bi < backends.size(); ++bi) {
                double mb_s = 0.0;
                bool found = false;
                for (const Row& row : rows) {
                    if (row.backend == static_cast<int>(bi) && row.width == wi &&
                        row.size == si && row.mode == Mode::Raw) {
                        mb_s = static_cast<double>(row.result.bytes) / 1e6 /
                            row.result.seconds;
                        found = true;
                        break;
                    }
                }
                if (found)
                    std::printf(" %.1f |", mb_s);
                else
                    std::printf(" - |");
            }
            std::printf("\n");
        }
    }

    /* --- verdict -------------------------------------------------------- */
    uint64_t sink = 0;
    for (const Row& row : rows)
        sink ^= row.result.sink;

    std::printf("\nsink: 0x%016llx\n", static_cast<unsigned long long>(sink));
    if (!all_identical) {
        std::printf("FAIL: backend digests differ - see the control-sum table above\n");
        return 5;
    }
    std::printf("PASS: %zu measurements, %zu backend(s), all digests identical "
        "(cldhashrt %s)\n",
        rows.size(), backends.size(), "u8/u16/u32/u64");
    return 0;
}
