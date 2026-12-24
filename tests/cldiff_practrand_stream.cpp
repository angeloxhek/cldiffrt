/*
 * CLDiffRT test - High-speed binary PRNG stream generator for stdout pipes.
 *
 * Purpose:
 *   Ports the upstream cldiff practrand_stream utility (test.cpp) to
 *   cldiffrt: emits an endless raw 64-bit stream of cldiff v1/v2/v3 for
 *   external batteries (PractRand, Dieharder, TestU01) through the
 *   runtime-dispatched library. The stream itself is byte-identical to
 *   the original cldiff - only the backend selection is now external.
 *
 * Role in the cldiffrt test suite:
 *   Validating statistical quality of the *dispatched* code paths; run as
 *   `cldiff_practrand_stream [1|2|3|v1|v2|v3] [p] [g] [w] [x] | RNG_test
 *   stdin64 ...`. Cross-platform: Win32 console APIs are replaced with
 *   POSIX write/isatty on non-Windows hosts.
 *
 * Requirements:
 *   - C++17, links against the cldiffrt library (no -march=native needed:
 *     the backend comes from the runtime dispatcher).
 *
 * Compatibility:
 *   - C++ only (console/stream I/O, no library internals touched).
 */

#include <iostream>
#include <cstdint>
#include <cstdlib>
#include <cerrno>
#include <cstring>
#include <cctype>
#include <cstdio>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#include <sys/resource.h>
#endif

#include "cldiffrt.h"

constexpr size_t BUFFER_WORDS = 16384;
constexpr size_t BUFFER_BYTES = BUFFER_WORDS * sizeof(uint64_t);

static_assert(CLDIFFRT_V2_BLOCK_SIZE > 0,
    "CLDIFFRT_V2_BLOCK_SIZE must be greater than 0.");
static_assert((CLDIFFRT_V2_BLOCK_SIZE & (CLDIFFRT_V2_BLOCK_SIZE - 1)) == 0,
    "CLDIFFRT_V2_BLOCK_SIZE must be a power of 2.");
static_assert(BUFFER_WORDS % CLDIFFRT_V2_BLOCK_SIZE == 0,
    "BUFFER_WORDS must be an exact multiple of CLDIFFRT_V2_BLOCK_SIZE.");
static_assert((CLDIFFRT_V2_BLOCK_SIZE * sizeof(uint64_t)) % 64 == 0,
    "Each V2 output block must preserve 64-byte alignment.");

static void disable_power_throttling() noexcept {
#ifdef _WIN32
    HANDLE hProc = GetCurrentProcess();
    SetPriorityClass(hProc, ABOVE_NORMAL_PRIORITY_CLASS);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    PROCESS_POWER_THROTTLING_STATE pt{};
    pt.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    pt.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    pt.StateMask = 0;
    SetProcessInformation(hProc, ProcessPowerThrottling, &pt, sizeof(pt));
#else
    /* Best-effort: higher priority shortens wall-clock time of the run. */
    (void)setpriority(PRIO_PROCESS, 0, -5);
#endif
}

static bool parse_u64_arg(const char* str, uint64_t& out) noexcept {
    if (!str) return false;
    while (std::isspace(static_cast<unsigned char>(*str))) {
        ++str;
    }
    if (*str == '\0' || *str == '-') return false;

    errno = 0;
    char* end = nullptr;
    unsigned long long val = std::strtoull(str, &end, 0);
    if (errno != 0 || end == str || *end != '\0') return false;
    out = static_cast<uint64_t>(val);
    return true;
}

#ifdef _WIN32
static bool write_all(HANDLE h, const void* data, DWORD size, DWORD& out_error) noexcept {
    const BYTE* p = static_cast<const BYTE*>(data);
    while (size != 0) {
        DWORD written = 0;
        if (!WriteFile(h, p, size, &written, nullptr)) {
            out_error = GetLastError();
            return false;
        }
        if (written == 0) {
            out_error = ERROR_WRITE_FAULT;
            return false;
        }
        p += written;
        size -= written;
    }
    return true;
}
#else
static bool write_all(int fd, const void* data, size_t size, int& out_error) noexcept {
    const unsigned char* p = static_cast<const unsigned char*>(data);
    while (size != 0) {
        ssize_t written = write(fd, p, size);
        if (written < 0) {
            if (errno == EINTR) continue;
            out_error = errno;
            return false;
        }
        if (written == 0) {
            out_error = EIO;
            return false;
        }
        p += written;
        size -= static_cast<size_t>(written);
    }
    return true;
}
#endif

static bool selftest_v2_overwrite_contract() {
    alignas(64) uint64_t buf_a[CLDIFFRT_V2_BLOCK_SIZE];
    alignas(64) uint64_t buf_b[CLDIFFRT_V2_BLOCK_SIZE];
    for (size_t i = 0; i < CLDIFFRT_V2_BLOCK_SIZE; ++i) {
        buf_a[i] = 0xAAAAAAAAAAAAAAAAULL;
        buf_b[i] = 0x5555555555555555ULL;
    }
    uint64_t p1 = 1, g1 = 2, w1 = 3, x1 = 4;
    uint64_t p2 = 1, g2 = 2, w2 = 3, x2 = 4;
    cldiffv2_fast(&p1, &g1, &w1, &x1, buf_a);
    cldiffv2_fast(&p2, &g2, &w2, &x2, buf_b);
    for (size_t i = 0; i < CLDIFFRT_V2_BLOCK_SIZE; ++i) {
        if (buf_a[i] != buf_b[i]) return false;
    }
    return true;
}

static void print_usage() {
    std::cerr << "Usage: cldiff_practrand_stream [<1|2|3|v1|v2|v3> [p] [g] [w] [x]]\n"
        << "  Default: version v3, deterministic state p=0, g=0, w=0, x=0.\n"
        << "  Seed format: unsigned 64-bit integer (e.g. 123, 0xFF or 077).\n"
        << "  Stream format: binary 64-bit words, no header (little-endian).\n"
        << "  Example:       cldiff_practrand_stream v3 | RNG_test stdin64 -tlmax 4TB -multithreaded\n";
}

int main(int argc, char* argv[]) {
    if (argc > 6) {
        std::cerr << "Error: too many arguments.\n";
        print_usage();
        return 1;
    }

    int version = 3;
    if (argc >= 2) {
        if (std::strcmp(argv[1], "1") == 0 || std::strcmp(argv[1], "v1") == 0) {
            version = 1;
        }
        else if (std::strcmp(argv[1], "2") == 0 || std::strcmp(argv[1], "v2") == 0) {
            version = 2;
        }
        else if (std::strcmp(argv[1], "3") == 0 || std::strcmp(argv[1], "v3") == 0) {
            version = 3;
        }
        else {
            std::cerr << "Error: unknown generator version '" << argv[1] << "'.\n";
            print_usage();
            return 1;
        }
    }

    uint64_t p = 0, g = 0, w = 0, x = 0;
    if ((argc >= 3 && !parse_u64_arg(argv[2], p)) ||
        (argc >= 4 && !parse_u64_arg(argv[3], g)) ||
        (argc >= 5 && !parse_u64_arg(argv[4], w)) ||
        (argc >= 6 && !parse_u64_arg(argv[5], x))) {
        std::cerr << "Error: invalid 64-bit seed argument.\n";
        print_usage();
        return 1;
    }

#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == NULL || hOut == INVALID_HANDLE_VALUE) {
        std::cerr << "Error: failed to get the standard output handle.\n";
        return 2;
    }
    if (GetFileType(hOut) == FILE_TYPE_CHAR) {
        DWORD console_mode = 0;
        if (GetConsoleMode(hOut, &console_mode)) {
            std::cerr << "Refusing: stdout is connected to an interactive console.\n"
                << "Pipe the binary stream (|) or redirect it (>).\n\n";
            print_usage();
            return 1;
        }
    }
#else
    if (isatty(STDOUT_FILENO)) {
        std::cerr << "Refusing: stdout is connected to an interactive terminal.\n"
            << "Pipe the binary stream (|) or redirect it (>).\n\n";
        print_usage();
        return 1;
    }
#endif

    if (version == 2 && !selftest_v2_overwrite_contract()) {
        std::cerr << "Error: cldiffv2_fast failed the full block overwrite self-test.\n";
        return 2;
    }

    disable_power_throttling();

    alignas(64) static uint64_t buffer[BUFFER_WORDS];
#ifdef _WIN32
    DWORD write_err = ERROR_SUCCESS;
#else
    int write_err = 0;
#endif

    if (version == 1) {
        uint64_t lp = p, lg = g;
        for (;;) {
            for (size_t i = 0; i < BUFFER_WORDS; ++i) {
                uint64_t tp = lp, tg = lg;
                buffer[i] = cldiff_fast(&tp, &tg);
                lp = tp; lg = tg;
            }
#ifdef _WIN32
            if (!write_all(hOut, buffer, static_cast<DWORD>(BUFFER_BYTES), write_err)) break;
#else
            if (!write_all(STDOUT_FILENO, buffer, BUFFER_BYTES, write_err)) break;
#endif
        }
    }
    else if (version == 2) {
        uint64_t lp = p, lg = g, lw = w, lx = x;
        for (;;) {
            for (size_t i = 0; i < BUFFER_WORDS; i += CLDIFFRT_V2_BLOCK_SIZE) {
                uint64_t tp = lp, tg = lg, tw = lw, tx = lx;
                cldiffv2_fast(&tp, &tg, &tw, &tx, &buffer[i]);
                lp = tp; lg = tg; lw = tw; lx = tx;
            }
#ifdef _WIN32
            if (!write_all(hOut, buffer, static_cast<DWORD>(BUFFER_BYTES), write_err)) break;
#else
            if (!write_all(STDOUT_FILENO, buffer, BUFFER_BYTES, write_err)) break;
#endif
        }
    }
    else {
        uint64_t lp = p, lg = g, lw = w, lx = x;
        for (;;) {
            for (size_t i = 0; i < BUFFER_WORDS; ++i) {
                uint64_t tp = lp, tg = lg, tw = lw, tx = lx;
                buffer[i] = cldiffv3_fast(&tp, &tg, &tw, &tx);
                lp = tp; lg = tg; lw = tw; lx = tx;
            }
#ifdef _WIN32
            if (!write_all(hOut, buffer, static_cast<DWORD>(BUFFER_BYTES), write_err)) break;
#else
            if (!write_all(STDOUT_FILENO, buffer, BUFFER_BYTES, write_err)) break;
#endif
        }
    }

#ifdef _WIN32
    if (write_err == ERROR_BROKEN_PIPE || write_err == ERROR_NO_DATA) {
        return 0;
    }
    std::cerr << "Error writing to the output stream (Win32 code: " << write_err << ").\n";
#else
    if (write_err == EPIPE) {
        return 0; /* downstream consumer closed the pipe - normal for pipelines */
    }
    std::cerr << "Error writing to the output stream (errno: " << write_err << ").\n";
#endif
    return 2;
}
