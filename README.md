# CLDiffRT — Runtime-Dispatched Constantless Difference Cryptography Family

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

**CLDiffRT (cldiffrt)** is the multi-file, **runtime-dispatched** descendant of
the single-header **[cldiff](https://github.com/angeloxhek/cldiff)** —
**Constantless Difference** cryptography family (v1 `cldiff`, v2 `cldiffv2`,
v3 `cldiffv3`) and of the `cldhash` hash family. It keeps **100%
mathematical and byte-for-byte compatibility** with the upstream
`cldiff`/`cldhash` reference vectors — same formulas, same rounds, same salt
derivation, same canonical little-endian stream order, same reference digests
— while moving the choice of the SIMD accelerator **outside the library**:

* **No CPUID, no `<cpuid.h>`, no `<intrin.h>`, not one line of assembly.**
  The library never probes the processor. The **host OS or the application**
  selects the active backend through a tiny pure-C API.
* **Safe by default:** until an explicit switch, `CLDIFFRT_BACKEND_SCALAR`
  is active — a cold start can never raise `SIGILL`.
* **100% freestanding:** every unit builds and runs with
  `-ffreestanding -nostdinc` in C11 and in C++17/C++20 (`extern "C"`), with
  zero external references (not even `memcpy`/`malloc`). The repository root
  ships **no** header that could shadow the OS's own `<stdint.h>`/`<stddef.h>`:
  the freestanding check gets those definitions, and its allocator, from
  `tests/freestanding_prelude.h` only.
* **Per-backend compilation:** each backend translation unit is built with
  exactly its own instruction flags — **never a global `-march=native`**.

### Generators and roles

The whole family uses **no secret constants**: every transition is built from
`+`, `^`, `&`, shifts and rotations by small numbers only, so there is nothing
in the state that an auditor would have to trust. Three generators cover three
different jobs:

| Generator | Role | State transition |
| :--- | :--- | :--- |
| `cldiffv1` (`cldiff_fast`) | **Fastest, non-cryptographic counter PRNG** — bulk Monte-Carlo / simulation streams | Coupled interleaved counter: `p` and `g` are tied by a carry chain over bit layers, so the state graph is **one cycle of length exactly 2^{2w}** for every width `w`, with no transient states (proof: [`PROOF_V1_CYCLE.md`](PROOF_V1_CYCLE.md)) |
| `cldiffv2` (`cldiffv2_fast`) | **Block generator** — 512-word keystream blocks, the engine under `cldhash` | Uniform **16 lanes** in every backend and build, with an unconditional per-block feed-forward folded into all outputs; a single geometry means the same bytes from SCALAR, SSE2, AVX2 and AVX-512 |
| `cldiffv3` (`cldiffv3_fast`) | **Cryptographic-grade generator** — keys, IVs, salts | Five rounds of mutual injection (`p ^= x`, `w ^= g`, …) with Klimov–Shamir `x + (x*x \| 5)` T-steps; no autonomous word can be inverted alone |

`cldhash` sits on top of `cldiffv2` and adds a Constantless Difference post-mix
for the narrow widths plus a T-function salt derived from
`(block index, size, layer)`, so digests are canonical in every backend and
every build.

### Repository layout

- **`cldiffrt.h`** — public PRNG API: backend selection + `cldiff`/`cldiffv2`/`cldiffv3`
  for `uint8_t..uint64_t` (C11 `_Generic`, C99 suffixes, C++ templates)
- **`cldhashrt.h`** — public hash API: allocator macros (`CLDHASHRT_MALLOC_FN`/`CLDHASHRT_FREE_FN`), block/stream/string layers for all widths
- **`src/cldiffrt_dispatch.c`**, **`src/cldhashrt_dispatch.c`** — runtime dispatchers
  (active vtable, `cldiffrt_set_backend` / `cldiffrt_get_backend` / `cldiffrt_backend_name`)
- **`src/cldiffrt_scalar.c` / `_sse2.c` / `_avx2.c` / `_avx512.c`** — PRNG backends
- **`src/cldhashrt_scalar.c` / `_sse2.c` / `_avx2.c` / `_avx512.c`** — hash backends
- **`src/*_backend_impl.inc`** — verbatim mathematical kernels shared by all backends
- **`tests/`** — the upstream suites (C11, C++17/20, SAC, GF(2) rank,
  cryptanalysis, PractRand stream) + the runtime equivalence test + the benchmark
  harnesses (`cldiff_bench`, `cldhashrt_bench`) + the freestanding check with its
  single `tests/freestanding_prelude.h` (C headers + allocator macros)
- **`PROOF_V1_CYCLE.md`** — full proof that the `cldiffv1` transition is one
  cycle of length 2^{2w}
- **`test_results/`** — recorded benchmark logs and summary tables per machine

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

# benchmarks (built as targets, never part of CTest)
cmake --build build --target cldiff_bench cldhashrt_bench
./build/cldhashrt_bench 250          # [budget_ms] [seed]
./build/cldiff_bench 0xDEAD 0xCAFE 0xBEEF 0x1337 3   # [p g w x duration threads]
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
    // One switch accelerates cldiff AND cldhash together.
    // Allocators are compile-time only: hosted builds default to
    // malloc/free; freestanding builds predefine CLDHASHRT_MALLOC_FN /
    // CLDHASHRT_FREE_FN (there is no runtime setter, by design).
    if (cldhashrt_set_backend(CLDIFFRT_BACKEND_AVX512) == 0)
        std::printf("backend: %s\n", cldhashrt_backend_name(cldhashrt_get_backend()));

    uint64_t p = 1, g = 2, w = 3, x = 4;
    uint64_t block[CLDIFFRT_V2_BLOCK_SIZE];
    cldiffv2_fast(&p, &g, &w, &x, block);         // typed template API
    uint64_t r = cldiffv3_fast(&p, &g, &w, &x);

    static uint64_t data[1024]{};
    auto digest = cldhash_hash_string(data, 1024); // std::string (C++17/20, hosted)

    std::printf("%llu %s\n", (unsigned long long)r, digest.c_str());
    return 0;
}
```

### Tests

| Test | What it proves |
| :--- | :--- |
| `backend_equivalence` | **Mandatory runtime test:** one run switches SCALAR → SSE2 → AVX2 → AVX512 (skipping ISAs the CPU lacks, detected in the test) and asserts byte-identical v1/v2/v3 streams for **all widths u8/u16/u32/u64** and identical `cldhashrt` digests, cross-checked with the constant-time digest comparison; also measures GB/s per backend |
| `cldhash_c11` / `cldhash_cpp17` / `cldhash_cpp20` | Hash-family reference vectors (canonical: byte-identical to upstream `cldhash`, incl. empty-input and NULL semantics) on **every backend**, plus the constant-time comparison API on all widths, C11 `_Generic` and C++17/C++20 template surfaces |
| `bench_smoke` | Short multi-threaded throughput smoke run of `cldiff_bench` across every executable backend |
| `cldhashrt_bench` *(target only, not in CTest)* | Hash-family throughput across **u8/u16/u32/u64** × **64 B / 4 KiB / 1 MiB / 16 MiB** (one-shot and incremental stream) × every CPU-executable backend; prints MB/s, GB/s and the 256-bit digest as a control sum, so speed and cross-backend identity are measured in one run |
| `sac_test` | Strict Avalanche Criterion / Hamming-weight suite, including the v1 layer-triangular invariant that follows from the single-cycle transition (`--quick` under sanitizers) |
| `gf2_rank` | Algebraic topology, T-function and F₂ matrix-rank suite: exactly one v1 state cycle of length 2^16 on the 8-bit reduction, zero Garden-of-Eden states |
| `cryptanalysis` | BIC, differentials, FWHT, Matsui, preimage/inversion suite: v1 transition proven to be a permutation on all 2^16 reduced states, coupled-step inversion 100 %, autonomous Hensel attack 0 % |
| `freestanding` | All library units + both headers compile with `-ffreestanding -nostdinc` in **C11, C++17 and C++20**, carry **zero external references** (no libc symbols at all), and a program built that way is **linked and run** — allocator macros, block API, stream API, empty input and PRNG included. No `freestanding/` headers exist in the tree: everything comes from `tests/freestanding_prelude.h` |

`cldiff_practrand_stream` pipes raw streams into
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

### Throughput (cldhashrt and cldiff)

Measured on the reference run `test_results/run_1_linux_kvm/` (Intel Xeon
@ 2.60 GHz, 2 logical cores, KVM guest; Release, `-O3` harness, per-file ISA
library flags, **never** a global `-march=native`). Speed is **input** bytes
per second (`GB = 10^9 B`); every number comes from the same binary that also
verified digest equality across all four backends.

`./build/cldhashrt_bench 250` — GB/s per backend:

| width | size | mode | scalar GB/s | sse2 GB/s | avx2 GB/s | avx512 GB/s |
| :--- | :--- | :--- | ---: | ---: | ---: | ---: |
| u8 | 64 B | raw | 0.018 | 0.032 | 0.031 | 0.028 |
| u8 | 4 KiB | raw | 0.117 | 0.237 | 0.230 | 0.200 |
| u8 | 1 MiB | raw | 0.130 | 0.250 | 0.235 | 0.185 |
| u8 | 1 MiB | stream | 0.123 | 0.219 | 0.213 | 0.164 |
| u8 | 16 MiB | raw | 0.129 | 0.247 | 0.252 | 0.206 |
| u8 | 16 MiB | stream | 0.126 | 0.214 | 0.221 | 0.161 |
| u16 | 64 B | raw | 0.023 | 0.034 | 0.035 | 0.030 |
| u16 | 4 KiB | raw | 0.278 | 0.396 | 0.352 | 0.329 |
| u16 | 1 MiB | raw | 0.328 | 0.483 | 0.445 | 0.397 |
| u16 | 1 MiB | stream | 0.317 | 0.457 | 0.434 | 0.325 |
| u16 | 16 MiB | raw | 0.332 | 0.472 | 0.486 | 0.380 |
| u16 | 16 MiB | stream | 0.304 | 0.443 | 0.462 | 0.381 |
| u32 | 64 B | raw | 0.024 | 0.036 | 0.044 | 0.041 |
| u32 | 4 KiB | raw | 0.476 | 0.695 | 0.822 | 0.825 |
| u32 | 1 MiB | raw | 0.676 | 1.018 | 1.107 | 1.170 |
| u32 | 1 MiB | stream | 0.603 | 0.885 | 0.967 | 0.929 |
| u32 | 16 MiB | raw | 0.658 | 0.964 | 1.117 | 0.965 |
| u32 | 16 MiB | stream | 0.595 | 0.845 | 0.950 | 0.818 |
| u64 | 64 B | raw | 0.026 | 0.029 | 0.038 | 0.036 |
| u64 | 4 KiB | raw | 1.512 | 1.605 | 2.140 | 2.246 |
| u64 | 1 MiB | raw | 1.508 | 1.642 | 2.202 | 2.339 |
| u64 | 1 MiB | stream | 1.124 | 1.189 | 1.429 | 1.475 |
| u64 | 16 MiB | raw | 1.355 | 1.472 | 1.861 | 2.063 |
| u64 | 16 MiB | stream | 1.072 | 1.148 | 1.237 | 1.361 |

`./build/cldiff_bench 0xDEADDEADDEADDEAD 0xCAFEABCDDEAD1234 0xDEAD1234CAFEABCD 0xCAFEDEAD1234ABCD 3`
— PRNG output-equivalent throughput (GB/s), measured under every executable
backend (3 s per stage):

| variant | backend | 1 thread | 2 threads |
| :--- | :--- | ---: | ---: |
| cldiff v1 | scalar | 0.644 | 1.319 |
| cldiff v1 | sse2 | 0.638 | 1.332 |
| cldiff v1 | avx2 | 0.692 | 1.389 |
| cldiff v1 | avx512 | 0.617 | 1.154 |
| cldiff v2 (512-word block) | scalar | 2.967 | 5.607 |
| cldiff v2 (512-word block) | sse2 | 3.134 | 6.798 |
| cldiff v2 (512-word block) | avx2 | 7.358 | 14.682 |
| cldiff v2 (512-word block) | **avx512** | **15.273** | **30.165** |
| cldiff v3 | scalar | 0.201 | 0.371 |
| cldiff v3 | sse2 | 0.174 | 0.394 |
| cldiff v3 | avx2 | 0.201 | 0.401 |
| cldiff v3 | avx512 | 0.153 | 0.307 |

The 16-lane geometry of `cldiffv2` is what pays off: **×5.1** from SCALAR to
AVX-512 on a single thread and **×2.5** from SCALAR to AVX2. `cldiffv1` and
`cldiffv3` are chained word-at-a-time generators, so they stay flat across
backends (AVX-512 even loses a little to the wider-vector frequency drop).

Notes: 64-byte inputs are bound by the fixed cost of one 512-word keystream
block per call, so their MB/s figure is inherently low (it is the API cost, not
a regression); the incremental stream API costs 10-25 % over one-shot hashing
because it copies into the batch buffer and keeps the upper layers. Full logs,
environment dump and the reproduction commands live in
[`test_results/run_1_linux_kvm/SUMMARY.md`](test_results/run_1_linux_kvm/SUMMARY.md).

### Mathematical guarantees

* Formulas, rounds, salt derivation and reference vectors are byte-for-byte
  those of the upstream `cldiff`/`cldhash` Constantless Difference family
  (see `src/*_backend_impl.inc`).
* **`cldiffv1` is one cycle.** The transition couples `p` and `g` with a
  carry chain over bit layers, so the state graph is a single permutation
  cycle of length exactly **2^{2w}** for every width, starting from every
  state including `(0,0)` and `p == g` — no transient, no short cycle
  ([`PROOF_V1_CYCLE.md`](PROOF_V1_CYCLE.md)).
* **Uniform 16-lane `cldiffv2`.** One geometry in every backend and every
  build, with the per-block feed-forward folded into all 16 outputs
  (`res ^= i0 ^ rotl(j0) ^ rotl(k0) ^ rotr(u0)`); `cldhash` inherits it, so
  digests cannot depend on the active backend or on compiler flags.
* **Avalanche at every width.** Widths `< 64 bit` finish with the
  Constantless Difference post-mix chain (per-word T-mixing + forward
  chaining), so each output bit flips with probability ~1/2 for any single
  flipped input bit at every width.
* **Salt.** Per-block `(index, size, layer)` seeds come from a bijective
  Klimov–Shamir T-function mixer — no magic constants, no short periods at
  any width.
* **Constant-time digest comparison.** `cldhashrt_bytes_equal_ct`,
  `cldhashrt_digest_equal_ct8/16/32/64` and the type-generic
  `cldhashrt_digest_equal_ct` (C11 `_Generic` macro / C++17 template) run in
  time independent of the data — no early exit, no data-dependent branch.
* **Canonical little-endian** byte-stream assembly and memcpy-style word
  loads: no alignment or aliasing UB, host-endian independent.
* **Empty input** (`data != NULL && count == 0`) is valid and hashes the
  empty message (`layers == 1`); `NULL` data always fails.
* **Allocators** are compile-time only (`CLDHASHRT_MALLOC_FN` /
  `CLDHASHRT_FREE_FN`; hosted default `malloc`/`free`) — no globals, no
  `set_allocators`.
* **Honest units:** `realsize` is always in bytes; crypt-block tail words
  retain keystream entropy (length separation lives in the salt).
* **No signed-overflow UB:** all `uint16_t` products go through the same
  zero-extend wrapping `CLDIFF_H_MUL`/`CLDHASHRT_H_MUL` path as the other
  widths — no width-dependent promotion.
* No backend ever changes a mathematical constant: only the machine code
  differs, never the output.

---

## RU / Русский

**CLDiffRT (cldiffrt)** — многофайловый потомок однофайлового семейства
[**cldiff**](https://github.com/angeloxhek/cldiff) — **Constantless Difference** —
с **runtime-диспетчеризацией**: выбор SIMD-ускорителя вынесен **из библиотеки
наружу** — его делает сама **ОС или приложение-хост** через крошечное чистое C
API. Математика и побайтовая совместимость с оригинальным
`cldiff`/`cldhash` сохранены на 100 %: те же формулы, те же раунды, та же
соль, тот же канонический little-endian порядок слов, те же эталонные
дайджесты.

### Ключевые свойства

* **0 строк ассемблера, нет CPUID, `<cpuid.h>`, `<intrin.h>`** — библиотека
  никогда не опрашивает процессор.
* **Безопасный старт:** до явной настройки активен `CLDIFFRT_BACKEND_SCALAR`,
  поэтому `SIGILL` при старте невозможен.
* **100% freestanding:** все единицы трансляции собираются **и работают** с
  `-ffreestanding -nostdinc` в C11 и C++17/C++20, давая **ноль внешних ссылок**
  (даже `memcpy`/`malloc`). В корне репозитория **нет** собственных
  `<stdint.h>`/`<stddef.h>`, способных перекрыть системные при подключении
  через `-I`: определения типов и аллокатор для freestanding-проверки берутся
  только из `tests/freestanding_prelude.h`.
* **Флаги — пофайлово:** каждый бэкенд компилируется только своими
  инструкциями (`-msse2`, `-mavx2`, `-mavx512f …`, `/arch:AVX2`,
  `/arch:AVX512`), глобального `-march=native` **нет**.
* На не-x86 SIMD-единицы собираются как алиасы scalar-кернелов — проект
  собирается везде.
* **Математика upstream `cldiff` без изменений:** единая 16-лейновая
  геометрия `cldiffv2` с feed-forward, сцепленный счётчик `cldiffv1` с единым
  циклом 2^{2w}, 5 раундов `cldiffv3`, лавинный пост-микс для u8/u16/u32,
  соль через T-функцию Климова–Шамира, канонический little-endian порядок
  слов, memcpy-загрузки без aliasing UB, корректный пустой ввод.
* **Постоянное по времени сравнение дайджестов:** `cldhashrt_bytes_equal_ct`,
  `cldhashrt_digest_equal_ct8/16/32/64` и типо-обобщённый
  `cldhashrt_digest_equal_ct` (C11 `_Generic`-макрос / шаблон C++17) — без
  раннего выхода и без ветвлений, зависящих от данных.
* **Аллокатор — только на этапе компиляции:** макросы
  `CLDHASHRT_MALLOC_FN`/`CLDHASHRT_FREE_FN`, никаких `set_allocators`.

### Генераторы и их роли

Во всём семействе **нет секретных констант**: каждый переход строится только
из `+`, `^`, `&`, сдвигов и вращений на малые числа, поэтому в состоянии нет
ничего, что пришлось бы принимать на веру. Три генератора закрывают три разные
задачи:

| Генератор | Роль | Переход состояния |
| :--- | :--- | :--- |
| `cldiffv1` (`cldiff_fast`) | **Самый быстрый НЕкриптографический счётчик** — потоковые вычисления, Монте-Карло, симуляции | Сцепленный перемежённый счётчик: `p` и `g` связаны переносной цепочкой по битовым слоям, поэтому граф состояний — **один цикл длины ровно 2^{2w}** при любой ширине `w`, без транзиентов (доказательство: [`PROOF_V1_CYCLE.md`](PROOF_V1_CYCLE.md)) |
| `cldiffv2` (`cldiffv2_fast`) | **Блочный генератор** — блок из 512 слов, ядро `cldhash` | Единые **16 лейнов** в любом бэкенде и любой сборке, плюс безусловный feed-forward блока, подмешанный во все выходы; одна геометрия — одни и те же байты из SCALAR, SSE2, AVX2 и AVX-512 |
| `cldiffv3` (`cldiffv3_fast`) | **Криптостойкий генератор** — ключи, IV, соль | Пять раундов взаимного воздействия (`p ^= x`, `w ^= g`, …) с T-шагами Климова–Шамира `x + (x*x \| 5)`; автономное обращение отдельного слова невозможно |

`cldhash` стоит поверх `cldiffv2` и добавляет Constantless Difference
пост-микс для узких ширин и соль из T-функции, выведенную из
`(индекс блока, размер, слой)`, поэтому дайджесты каноничны в любом бэкенде и
любой сборке.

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

# бенчмарки — отдельные цели, в CTest не входят
cmake --build build --target cldiff_bench cldhashrt_bench
./build/cldhashrt_bench 250                       # [бюджет_мс] [seed]
./build/cldiff_bench 0xDEAD 0xCAFE 0xBEEF 0x1337 3  # [p g w x длительность потоки]
```

Обязательный тест `backend_equivalence` в одном запуске принудительно
переключает диспетчер `SCALAR → SSE2 → AVX2 → AVX512` (пропуская недоступные
CPU ISA) и проверяет абсолютную побайтовую идентичность потоков
`cldiffv1/v2/v3` для всех ширин (`u8/u16/u32/u64`), хэшей `cldhashrt` и
пустого ввода — с дополнительной сверкой через постоянное по времени
сравнение дайджестов, — а также замеряет скорость каждого бэкенда в
рантайме. Все остальные сюиты (`cldhash_c11`, `cldhash_cpp17/20`, `sac_test`,
`gf2_rank`, `cryptanalysis`) прогоняют свои проверки под каждым доступным
бэкендом.

### Структура

```
cldiffrt.h            публичный API PRNG (диспетчеризация + v1/v2/v3)
cldhashrt.h           публичный API хэша (макросы аллокаторов, block/stream/string)
src/                  диспетчеры, бэкенды (scalar/sse2/avx2/avx512) и impl
PROOF_V1_CYCLE.md     доказательство единого цикла cldiffv1 длины 2^{2w}
tests/                тесты upstream + equiv + бенчмарки + freestanding
                      (единственный freestanding-заголовок — прелюдия)
test_results/         зафиксированные логи и сводные таблицы по машинам
```

### Скорости (cldhashrt и cldiff)

Замеры эталонного прогона `test_results/run_1_linux_kvm/` (Intel Xeon
@ 2.60 GHz, 2 логических ядра, KVM-гость; Release, `-O3` у бенчмарк-харнессов,
пофайловые ISA-флаги библиотеки, глобального `-march=native` **нет**).
Скорость — по **входным** байтам (`GB = 10^9 байт`). Один и тот же бинарник
одновременно подтвердил побайтовую идентичность дайджестов всех бэкендов.

`./build/cldhashrt_bench 250` — ГБ/с по бэкендам:

| width | size | mode | scalar GB/s | sse2 GB/s | avx2 GB/s | avx512 GB/s |
| :--- | :--- | :--- | ---: | ---: | ---: | ---: |
| u8 | 64 B | raw | 0.018 | 0.032 | 0.031 | 0.028 |
| u8 | 4 KiB | raw | 0.117 | 0.237 | 0.230 | 0.200 |
| u8 | 1 MiB | raw | 0.130 | 0.250 | 0.235 | 0.185 |
| u8 | 1 MiB | stream | 0.123 | 0.219 | 0.213 | 0.164 |
| u8 | 16 MiB | raw | 0.129 | 0.247 | 0.252 | 0.206 |
| u8 | 16 MiB | stream | 0.126 | 0.214 | 0.221 | 0.161 |
| u16 | 64 B | raw | 0.023 | 0.034 | 0.035 | 0.030 |
| u16 | 4 KiB | raw | 0.278 | 0.396 | 0.352 | 0.329 |
| u16 | 1 MiB | raw | 0.328 | 0.483 | 0.445 | 0.397 |
| u16 | 1 MiB | stream | 0.317 | 0.457 | 0.434 | 0.325 |
| u16 | 16 MiB | raw | 0.332 | 0.472 | 0.486 | 0.380 |
| u16 | 16 MiB | stream | 0.304 | 0.443 | 0.462 | 0.381 |
| u32 | 64 B | raw | 0.024 | 0.036 | 0.044 | 0.041 |
| u32 | 4 KiB | raw | 0.476 | 0.695 | 0.822 | 0.825 |
| u32 | 1 MiB | raw | 0.676 | 1.018 | 1.107 | 1.170 |
| u32 | 1 MiB | stream | 0.603 | 0.885 | 0.967 | 0.929 |
| u32 | 16 MiB | raw | 0.658 | 0.964 | 1.117 | 0.965 |
| u32 | 16 MiB | stream | 0.595 | 0.845 | 0.950 | 0.818 |
| u64 | 64 B | raw | 0.026 | 0.029 | 0.038 | 0.036 |
| u64 | 4 KiB | raw | 1.512 | 1.605 | 2.140 | 2.246 |
| u64 | 1 MiB | raw | 1.508 | 1.642 | 2.202 | 2.339 |
| u64 | 1 MiB | stream | 1.124 | 1.189 | 1.429 | 1.475 |
| u64 | 16 MiB | raw | 1.355 | 1.472 | 1.861 | 2.063 |
| u64 | 16 MiB | stream | 1.072 | 1.148 | 1.237 | 1.361 |

`./build/cldiff_bench 0xDEADDEADDEADDEAD 0xCAFEABCDDEAD1234 0xDEAD1234CAFEABCD 0xCAFEDEAD1234ABCD 3`
— эквивалентная скорость выхода PRNG (ГБ/с), замер под каждым исполняемым
бэкендом (3 с на этап):

| вариант | бэкенд | 1 поток | 2 потока |
| :--- | :--- | ---: | ---: |
| cldiff v1 | scalar | 0.644 | 1.319 |
| cldiff v1 | sse2 | 0.638 | 1.332 |
| cldiff v1 | avx2 | 0.692 | 1.389 |
| cldiff v1 | avx512 | 0.617 | 1.154 |
| cldiff v2 (блок 512 слов) | scalar | 2.967 | 5.607 |
| cldiff v2 (блок 512 слов) | sse2 | 3.134 | 6.798 |
| cldiff v2 (блок 512 слов) | avx2 | 7.358 | 14.682 |
| cldiff v2 (блок 512 слов) | **avx512** | **15.273** | **30.165** |
| cldiff v3 | scalar | 0.201 | 0.371 |
| cldiff v3 | sse2 | 0.174 | 0.394 |
| cldiff v3 | avx2 | 0.201 | 0.401 |
| cldiff v3 | avx512 | 0.153 | 0.307 |

Именно 16-лейновая геометрия `cldiffv2` и даёт выигрыш: **×5.1** от SCALAR к
AVX-512 на одном потоке и **×2.5** от SCALAR к AVX2. `cldiffv1` и `cldiffv3`
— цепочечные пословные генераторы, поэтому по бэкендам они плоские (на
AVX-512 даже чуть теряют из-за снижения частоты на широких векторах).

Пояснения: входы 64 Б ограничены фиксированной стоимостью одного блока
кейстрима (512 слов) на вызов — это стоимость API, а не регрессия; потоковый
API дороже one-shot на 10–25 % из-за копирования в batch-буфер и верхних
слоёв. Полные логи, окружение и команды воспроизведения —
[`test_results/run_1_linux_kvm/SUMMARY.md`](test_results/run_1_linux_kvm/SUMMARY.md).

Лицензия — **MIT**. Оригинальный проект-потребитель:
**[AOS](https://github.com/angeloxhek/AOS)**.

> *Love and kisses to everyone! I hope you enjoy my projects.* 🤍
