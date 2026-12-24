# CLDiffRT — Runtime-Dispatched CLDiff PRNG Family

[🇺🇸 English](#en--english) | [🇷🇺 Русский](#ru--русский)

<div align="center">
  <img src="https://img.shields.io/badge/C11-00599C?style=for-the-badge&logo=c&logoColor=white" />
  <img src="https://img.shields.io/badge/C%2B%2B17%2F20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white" />
  <img src="https://img.shields.io/badge/OSDev-000000?style=for-the-badge&logo=linux&logoColor=white" />
  <img src="https://img.shields.io/badge/Freestanding-Success?style=for-the-badge" />
  <img src="https://img.shields.io/badge/Runtime--Dispatch-0%20asm%20%C2%B7%20no%20CPUID-blueviolet?style=for-the-badge" />
  <img src="https://img.shields.io/badge/SIMD-SSE2%20%7C%20AVX2%20%7C%20AVX-512-blueviolet?style=for-the-badge" />
</div>

---

## EN / English

**CLDiffRT (cldiffrt)** is the multi-file, **runtime-dispatched** descendant of the
single-header [cldiff](https://github.com/angeloxhek/cldiff) PRNG family
(v1 `cldiff`, v2 `cldiffv2`, v3 `cldiffv3`) and the `cldhash` hash family.
It keeps **100% mathematical and byte-for-byte compatibility** with the original
`cldiff`/`cldhash` reference vectors while moving the choice of the SIMD
accelerator **outside the library**:

* **No CPUID, no `<cpuid.h>`, no `<intrin.h>`, not one line of assembly.**
  The library never probes the processor. The **host OS or the application**
  selects the active backend through a tiny pure-C API.
* **Safe by default:** until an explicit switch, `CLDIFFRT_BACKEND_SCALAR`
  is active — a cold start can never raise `SIGILL`.
* **100% freestanding:** every unit builds with `-ffreestanding -nostdinc`
  in C11 and in C++17/C++20 (`extern "C"`); minimal headers are shipped in
  `freestanding/`.
* **Per-backend compilation:** each backend translation unit is built with
  exactly its own instruction flags — **never a global `-march=native`**.

### Repository layout

- **`cldiffrt.h`** — public PRNG API: backend selection + `cldiff`/`cldiffv2`/`cldiffv3`
  for `uint8_t..uint64_t` (C11 `_Generic`, C99 suffixes, C++ templates)
- **`cldhashrt.h`** — public hash API: allocators, block/stream/string layers for all widths
- **`src/cldiffrt_dispatch.c`**, **`src/cldhashrt_dispatch.c`** — runtime dispatchers
  (active vtable, `cldiffrt_set_backend` / `cldiffrt_get_backend` / `cldiffrt_backend_name`)
- **`src/cldiffrt_scalar.c` / `_sse2.c` / `_avx2.c` / `_avx512.c`** — PRNG backends
- **`src/cldhashrt_scalar.c` / `_sse2.c` / `_avx2.c` / `_avx512.c`** — hash backends
- **`src/*_backend_impl.inc`** — verbatim mathematical kernels shared by all backends
- **`freestanding/`** — minimal `stdint.h` / `stddef.h` / `stdbool.h` / `cstdint` / `cstddef`
- **`tests/`** — adapted upstream suites + runtime equivalence + freestanding check

### Backend selection API (called by the OS / host application)

```c
typedef enum cldiffrt_backend {
    CLDIFFRT_BACKEND_SCALAR = 0,   /* default, always safe   */
    CLDIFFRT_BACKEND_SSE2,
    CLDIFFRT_BACKEND_AVX2,
    CLDIFFRT_BACKEND_AVX512
} cldiffrt_backend_t;

int                cldiffrt_set_backend(cldiffrt_backend_t backend);  /* 0 ok, <0 not built */
cldiffrt_backend_t cldiffrt_get_backend(void);
const char*        cldiffrt_backend_name(cldiffrt_backend_t backend);
int                cldiffrt_backend_available(cldiffrt_backend_t backend);

/* identical aliases for the hash family (one switch drives both) */
int                cldhashrt_set_backend(cldiffrt_backend_t backend);
cldiffrt_backend_t cldhashrt_get_backend(void);
```

The caller is responsible for only requesting instruction sets the machine
actually supports (the OS already knows this — e.g. from its own feature
tables); the library stores the choice and never executes a probe.

### Build (CMake)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Options:

* `-DCLDIFFRT_SANITIZE=ON` — AddressSanitizer + UBSan build (`ctest` re-run covers it)
* `-DCLDIFFRT_BUILD_TESTS=OFF` — library only

Instruction flags are applied **per file** (see `CMakeLists.txt`):

| Backend | GCC/Clang                | MSVC          |
| :------ | :----------------------- | :------------ |
| scalar  | base ISA (`-mno-sse2`)   | default       |
| sse2    | `-msse2`                 | default (x64) |
| avx2    | `-mavx2`                 | `/arch:AVX2`  |
| avx512  | `-mavx512f -mavx512dq -mavx512bw -mavx512vl` | `/arch:AVX512` |

On non-x86 targets the SIMD units compile as thin aliases over the scalar
kernels (`CLDIFFRT_SIMD_ALIAS`), so the project builds everywhere.

### Usage example (C)

```c
#include "cldiffrt.h"
#include <stdio.h>

int main(void) {
    uint64_t p = 0xdead, g = 0xcafe, w = 0xbeef, x = 0x1337;
    uint64_t block[CLDIFFRT_V2_BLOCK_SIZE];

    /* The OS/host decides: this CPU has AVX2 -> use it. */
    if (cldiffrt_set_backend(CLDIFFRT_BACKEND_AVX2) == 0)
        printf("backend: %s\n", cldiffrt_backend_name(cldiffrt_get_backend()));

    uint64_t r1 = cldiff_fast(&p, &g);            /* C11 _Generic / C99 */
    cldiffv2_fast(&p, &g, &w, &x, block);         /* 512-word block     */
    uint64_t r3 = cldiffv3_fast(&p, &g, &w, &x);

    printf("%llu %llu %llu\n", (unsigned long long)r1,
           (unsigned long long)block[0], (unsigned long long)r3);
    return 0;
}
```

### Usage example (C++)

```cpp
#include "cldiffrt.h"
#include "cldhashrt.h"
#include <cstdio>
#include <cstdlib>

int main() {
    cldhashrt_set_allocators(std::malloc, std::free);

    // One switch accelerates cldiff AND cldhash together.
    if (cldhashrt_set_backend(CLDIFFRT_BACKEND_AVX512) == 0)
        std::printf("backend: %s\n", cldhashrt_backend_name(cldhashrt_get_backend()));

    uint64_t p = 1, g = 2, w = 3, x = 4;
    uint64_t block[CLDIFFRT_V2_BLOCK_SIZE];
    cldiffv2_fast(&p, &g, &w, &x, block);         // typed template API
    uint64_t r = cldiffv3_fast(&p, &g, &w, &x);

    static uint64_t data[1024]{};
    auto digest = cldhash_hash_string(data, 1024); // std::string (C++20)

    std::printf("%llu %s\n", (unsigned long long)r, digest.c_str());
    return 0;
}
```

### Tests

| Test | What it proves |
| :--- | :--- |
| `backend_equivalence` | **Mandatory runtime test:** one run switches SCALAR → SSE2 → AVX2 → AVX512 (skipping ISAs the CPU lacks, detected in the test) and asserts byte-identical v1/v2/v3 streams for **all widths u8/u16/u32/u64** and identical `cldhashrt` digests; also measures GB/s per backend |
| `cldhash_c11` / `cldhash_cpp20` | Hash-family reference vectors (byte-identical to original `cldhash`) on every backend, C11 and C++20 surfaces |
| `bench_smoke` | Multi-threaded throughput benchmark smoke run (adapted `test2`) |
| `sac_test` | Strict Avalanche Criterion / Hamming-weight suite (adapted `test3`; `--quick` under sanitizers) |
| `gf2_rank` | Algebraic topology, T-function and F₂ matrix-rank suite (adapted `test4`) |
| `cryptanalysis` | BIC, differentials, FWHT, Matsui, preimage/inversion suite (adapted `test5`) |
| `freestanding` | All library units + both headers compile with `-ffreestanding -nostdinc` in **C11, C++17 and C++20** |

`cldiff_practrand_stream` (adapted `test`) pipes raw streams into
PractRand/Dieharder/TestU01:

```bash
./build/cldiff_practrand_stream v2 | RNG_test stdin64 -tlmax 1TB -multithreaded
```

Full verification (release + sanitizers):

```bash
cmake -B build        && cmake --build build        && ctest --test-dir build        --output-on-failure
cmake -B build-asan -DCLDIFFRT_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug \
      && cmake --build build-asan && ctest --test-dir build-asan --output-on-failure
```

### Mathematical guarantees

* Formulas, rounds, constants and reference vectors are copied verbatim from
  the original `cldiff.h`/`cldhash.h` (see `src/*_backend_impl.inc`).
* The v2 lane geometry is pinned to the reference AVX2 configuration
  (8 lanes) in **every** backend, because the v2 feed-forward state folds
  exactly `LANES` lane states — pinning it is what makes Scalar/SSE2/AVX2/
  AVX-512 bit-identical to each other and to the upstream reference results.
* No backend ever changes a mathematical constant: only the machine code
  differs, never the output.

---

## RU / Русский

**CLDiffRT (cldiffrt)** — многофайловый потомок однофайлового семейства
[**cldiff**](https://github.com/angeloxhek/cldiff) с **runtime-диспетчеризацией**:
выбор SIMD-ускорителя вынесен **из библиотеки наружу** — его делает сама
**ОС или приложение-хост** через крошечное чистое C API. Математика и
побайтовая совместимость с оригинальным `cldiff`/`cldhash` сохранены на 100%.

### Ключевые свойства

* **0 строк ассемблера, нет CPUID, `<cpuid.h>`, `<intrin.h>`** — библиотека
  никогда не опрашивает процессор.
* **Безопасный старт:** до явной настройки активен `CLDIFFRT_BACKEND_SCALAR`,
  поэтому `SIGILL` при старте невозможен.
* **100% freestanding:** сборка всех единиц трансляции с
  `-ffreestanding -nostdinc` в C11 и C++17/C++20 (заголовки в `freestanding/`).
* **Флаги — пофайлово:** каждый бэкенд компилируется только своими
  инструкциями (`-msse2`, `-mavx2`, `-mavx512f …`, `/arch:AVX2`,
  `/arch:AVX512`), глобального `-march=native` **нет**.
* На не-x86 SIMD-единицы собираются как алиасы scalar-кернелов — проект
  собирается везде.

### API выбора ускорителя (вызывает ОС / приложение)

```c
int                cldiffrt_set_backend(cldiffrt_backend_t backend); /* 0 / <0 */
cldiffrt_backend_t cldiffrt_get_backend(void);
const char*        cldiffrt_backend_name(cldiffrt_backend_t backend);
```

Аналогичные `cldhashrt_set_backend` / `cldhashrt_get_backend` / … — единый
переключатель: одно обращение ускоряет и `clddiff`, и `cldhash`. Вызывающая
сторона обязана запрашивать только те ISA, которые поддерживает машина.

### Сборка и тесты

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure        # обычный прогон
cmake -B build-asan -DCLDIFFRT_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-asan
ctest --test-dir build-asan --output-on-failure   # ASan + UBSan
```

Обязательный тест `backend_equivalence` в одном запуске принудительно
переключает диспетчер `SCALAR → SSE2 → AVX2 → AVX512` (пропуская недоступные
CPU ISA) и проверяет абсолютную побайтовую идентичность потоков
`cldiffv1/v2/v3` для всех ширин (`u8/u16/u32/u64`) и хэшей `cldhashrt`,
плюс замеряет скорость каждого бэкенда в рантайме.

### Структура

```
cldiffrt.h            публичный API PRNG (диспетчеризация + v1/v2/v3)
cldhashrt.h           публичный API хэша (allocators, block/stream/string)
src/                  диспетчеры, бэкенды (scalar/sse2/avx2/avx512) и impl
freestanding/         минимальные stdint/stddef/stdbool/cstdint/cstddef
tests/                адаптированные тесты upstream + equiv + freestanding
```

Лицензия — **MIT**. Оригинальный проект-потребитель:
**[AOS](https://github.com/angeloxhek/AOS)**.

> *Love and kisses to everyone! I hope you enjoy my projects.* 🤍
