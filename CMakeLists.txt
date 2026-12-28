# CLDiffRT - runtime-dispatched CLDiff PRNG family
#
# Build layout:
#   - Library `cldiffrt` (static): public headers cldiffrt.h / cldhashrt.h
#     plus one translation unit per backend per family. NEVER compiled with
#     a global -march=native: every backend unit gets exactly its own
#     instruction flags so the four ISA levels can coexist in one binary.
#   - Tests: adapted upstream suites + the runtime backend-equivalence
#     test + the freestanding (-ffreestanding -nostdinc) verification.
#
# Options:
#   -DCLDIFFRT_SANITIZE=ON   -> build with AddressSanitizer+UBSan
#   -DCLDIFFRT_BUILD_TESTS=OFF -> library only

cmake_minimum_required(VERSION 3.20)
project(cldiffrt VERSION 3.0.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CLDIFFRT_BUILD_TESTS "Build the cldiffrt test suite" ON)
option(CLDIFFRT_SANITIZE "Enable AddressSanitizer + UBSan" OFF)

if(CLDIFFRT_SANITIZE)
    if(MSVC)
        message(WARNING "CLDIFFRT_SANITIZE: sanitizers are not configured for MSVC; ignoring")
    else()
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

include(CheckCCompilerFlag)

# ---------------------------------------------------------------------------
# Target architecture probing: x86 gets four real backends; every other
# architecture compiles the SIMD units as thin aliases over the scalar
# kernels (see CLDIFFRT_SIMD_ALIAS in the backend sources), so the project
# builds everywhere.
# ---------------------------------------------------------------------------
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64|i[3-6]86|x86)$")
    set(CLDIFFRT_TARGET_X86 TRUE)
else()
    set(CLDIFFRT_TARGET_X86 FALSE)
endif()

set(CLDIFFRT_SSE2_FLAGS "")
set(CLDIFFRT_AVX2_FLAGS "")
set(CLDIFFRT_AVX512_FLAGS "")

if(CLDIFFRT_TARGET_X86)
    if(MSVC)
        # MSVC: SSE2 is the default on x64; AVX2/AVX512 via /arch.
        set(CLDIFFRT_AVX2_FLAGS "/arch:AVX2")
        set(CLDIFFRT_AVX512_FLAGS "/arch:AVX512")
        check_c_compiler_flag("/arch:AVX2" CLDIFFRT_HAVE_AVX2_FLAG)
        check_c_compiler_flag("/arch:AVX512" CLDIFFRT_HAVE_AVX512_FLAG)
    else()
        set(CLDIFFRT_SSE2_FLAGS "-msse2")
        set(CLDIFFRT_AVX2_FLAGS "-mavx2")
        set(CLDIFFRT_AVX512_FLAGS "-mavx512f;-mavx512dq;-mavx512bw;-mavx512vl")
        check_c_compiler_flag("-msse2" CLDIFFRT_HAVE_SSE2_FLAG)
        check_c_compiler_flag("-mavx2" CLDIFFRT_HAVE_AVX2_FLAG)
        check_c_compiler_flag("-mavx512f" CLDIFFRT_HAVE_AVX512_FLAG)
    endif()
    if(NOT CLDIFFRT_HAVE_SSE2_FLAG)
        set(CLDIFFRT_SSE2_FLAGS "")
    endif()
    if(NOT CLDIFFRT_HAVE_AVX2_FLAG)
        set(CLDIFFRT_AVX2_FLAGS "")
    endif()
    if(NOT CLDIFFRT_HAVE_AVX512_FLAG)
        set(CLDIFFRT_AVX512_FLAGS "")
    endif()
endif()

# ---------------------------------------------------------------------------
# Library sources
# ---------------------------------------------------------------------------
set(CLDIFFRT_C_SOURCES
    src/cldiffrt_dispatch.c
    src/cldiffrt_scalar.c
    src/cldiffrt_sse2.c
    src/cldiffrt_avx2.c
    src/cldiffrt_avx512.c
    src/cldhashrt_dispatch.c
    src/cldhashrt_scalar.c
    src/cldhashrt_sse2.c
    src/cldhashrt_avx2.c
    src/cldhashrt_avx512.c
)

add_library(cldiffrt STATIC ${CLDIFFRT_C_SOURCES})
add_library(cldiffrt::cldiffrt ALIAS cldiffrt)

target_include_directories(cldiffrt
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# ---------------------------------------------------------------------------
# Per-file instruction flags. CRITICAL: no global -march=native anywhere.
#   scalar  -> base ISA only (-mno-sse2 on x86 GCC/Clang; nothing on MSVC)
#   sse2    -> -msse2
#   avx2    -> -mavx2  / /arch:AVX2
#   avx512  -> -mavx512f -mavx512dq -mavx512bw -mavx512vl / /arch:AVX512
# Non-x86: SIMD units compile as scalar aliases (CLDIFFRT_SIMD_ALIAS).
# ---------------------------------------------------------------------------
if(CLDIFFRT_TARGET_X86)
    if(NOT MSVC)
        set_source_files_properties(src/cldiffrt_scalar.c src/cldhashrt_scalar.c
            PROPERTIES COMPILE_OPTIONS "-mno-sse2")
    endif()

    if(CLDIFFRT_SSE2_FLAGS)
        set_source_files_properties(src/cldiffrt_sse2.c src/cldhashrt_sse2.c
            PROPERTIES COMPILE_OPTIONS "${CLDIFFRT_SSE2_FLAGS}")
    else()
        set_source_files_properties(src/cldiffrt_sse2.c src/cldhashrt_sse2.c
            PROPERTIES COMPILE_DEFINITIONS CLDIFFRT_SIMD_ALIAS=1)
    endif()

    if(CLDIFFRT_AVX2_FLAGS)
        set_source_files_properties(src/cldiffrt_avx2.c src/cldhashrt_avx2.c
            PROPERTIES COMPILE_OPTIONS "${CLDIFFRT_AVX2_FLAGS}")
    else()
        set_source_files_properties(src/cldiffrt_avx2.c src/cldhashrt_avx2.c
            PROPERTIES COMPILE_DEFINITIONS CLDIFFRT_SIMD_ALIAS=1)
    endif()

    if(CLDIFFRT_AVX512_FLAGS)
        set_source_files_properties(src/cldiffrt_avx512.c src/cldhashrt_avx512.c
            PROPERTIES COMPILE_OPTIONS "${CLDIFFRT_AVX512_FLAGS}")
    else()
        set_source_files_properties(src/cldiffrt_avx512.c src/cldhashrt_avx512.c
            PROPERTIES COMPILE_DEFINITIONS CLDIFFRT_SIMD_ALIAS=1)
    endif()
else()
    # Non-x86: SIMD units are aliases over the scalar kernels.
    set_source_files_properties(
        src/cldiffrt_sse2.c  src/cldiffrt_avx2.c  src/cldiffrt_avx512.c
        src/cldhashrt_sse2.c src/cldhashrt_avx2.c src/cldhashrt_avx512.c
        PROPERTIES COMPILE_DEFINITIONS CLDIFFRT_SIMD_ALIAS=1)
endif()

if(NOT MSVC)
    target_compile_options(cldiffrt PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(CLDIFFRT_BUILD_TESTS)
    enable_testing()

    find_package(Threads REQUIRED)

    # OpenMP is optional (used by the heavy statistical suites).
    find_package(OpenMP QUIET)

    # --- runtime backend equivalence + throughput (the mandatory test) ---
    add_executable(cldiff_backend_equiv_test tests/cldiff_backend_equiv_test.cpp)
    target_link_libraries(cldiff_backend_equiv_test PRIVATE cldiffrt Threads::Threads)
    if(NOT MSVC)
        target_compile_options(cldiff_backend_equiv_test PRIVATE -O2 -Wall -Wextra)
    endif()
    add_test(NAME backend_equivalence COMMAND cldiff_backend_equiv_test)

    # --- cldhash family (C11 + C++17 + C++20) ---
    add_executable(cldhash_test_c11 tests/cldhash_test_c11.c)
    target_link_libraries(cldhash_test_c11 PRIVATE cldiffrt Threads::Threads)
    if(NOT MSVC)
        target_compile_options(cldhash_test_c11 PRIVATE -O2 -Wall -Wextra)
    endif()
    add_test(NAME cldhash_c11 COMMAND cldhash_test_c11)

    add_executable(cldhash_test_cpp tests/cldhash_test_cpp.cpp)
    target_link_libraries(cldhash_test_cpp PRIVATE cldiffrt Threads::Threads)
    set_target_properties(cldhash_test_cpp PROPERTIES CXX_STANDARD 20)
    if(NOT MSVC)
        target_compile_options(cldhash_test_cpp PRIVATE -O2 -Wall -Wextra)
    endif()
    add_test(NAME cldhash_cpp20 COMMAND cldhash_test_cpp)

    # Same suite in C++17 (the template layer is standard-agnostic since
    # the P1-P8 sync: concepts only when __cplusplus >= 202002L).
    add_executable(cldhash_test_cpp17 tests/cldhash_test_cpp.cpp)
    target_link_libraries(cldhash_test_cpp17 PRIVATE cldiffrt Threads::Threads)
    set_target_properties(cldhash_test_cpp17 PROPERTIES CXX_STANDARD 17)
    if(NOT MSVC)
        target_compile_options(cldhash_test_cpp17 PRIVATE -O2 -Wall -Wextra)
    endif()
    add_test(NAME cldhash_cpp17 COMMAND cldhash_test_cpp17)

    # --- upstream suites, adapted to cldiffrt (short runtimes) ---
    add_executable(cldiff_practrand_stream tests/cldiff_practrand_stream.cpp)
    target_link_libraries(cldiff_practrand_stream PRIVATE cldiffrt Threads::Threads)
    if(NOT MSVC)
        target_compile_options(cldiff_practrand_stream PRIVATE -O2 -Wall -Wextra)
    endif()

    add_executable(cldiff_bench tests/cldiff_bench.cpp)
    target_link_libraries(cldiff_bench PRIVATE cldiffrt Threads::Threads)
    if(NOT MSVC)
        # -O3 for the benchmark harness only; the library itself keeps its
        # per-file ISA flags and is never built with a global -march=native.
        target_compile_options(cldiff_bench PRIVATE -O3 -Wall -Wextra)
    endif()
    add_test(NAME bench_smoke COMMAND cldiff_bench 0x1 0x2 0x3 0x4 1 2)

    # Hash-family throughput benchmark (widths x sizes x backends). Built as a
    # benchmark target only: it is deliberately NOT added to CTest, so it can
    # never slow down or gate the correctness suite. It self-detects the
    # executable backends and verifies digest equality while measuring.
    add_executable(cldhashrt_bench tests/cldhashrt_bench.cpp)
    target_link_libraries(cldhashrt_bench PRIVATE cldiffrt Threads::Threads)
    set_target_properties(cldhashrt_bench PROPERTIES CXX_STANDARD 17)
    if(NOT MSVC)
        target_compile_options(cldhashrt_bench PRIVATE -O3 -Wall -Wextra)
    endif()
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # GCC 12 false positive: at -O3 with this call shape it claims a
        # write "at offset 1..3 into byte_tail[1]" in the u8 stream tail
        # path, although for sizeof(TYPE) == 1 the "tail_bytes != 0" branch
        # is provably dead (tail_bytes < 1 is required to get there).
        # Verified clean at runtime by the ASan+UBSan build of this target.
        target_compile_options(cldhashrt_bench PRIVATE -Wno-stringop-overflow)
    endif()

    add_executable(cldiff_sac_test tests/cldiff_sac_test.cpp)
    target_link_libraries(cldiff_sac_test PRIVATE cldiffrt Threads::Threads)
    if(NOT MSVC)
        target_compile_options(cldiff_sac_test PRIVATE -O2 -Wall -Wextra)
    endif()
    if(CLDIFFRT_SANITIZE)
        # Sanitizer runs are ~10x slower; use the CI quick mode.
        add_test(NAME sac_test COMMAND cldiff_sac_test --quick)
    else()
        add_test(NAME sac_test COMMAND cldiff_sac_test)
    endif()

    add_executable(cldiff_gf2_rank tests/cldiff_gf2_rank.cpp)
    target_link_libraries(cldiff_gf2_rank PRIVATE cldiffrt Threads::Threads)
    set_target_properties(cldiff_gf2_rank PROPERTIES CXX_STANDARD 20)
    if(OpenMP_CXX_FOUND)
        target_link_libraries(cldiff_gf2_rank PRIVATE OpenMP::OpenMP_CXX)
    endif()
    if(NOT MSVC)
        target_compile_options(cldiff_gf2_rank PRIVATE -O2 -Wall -Wextra)
    endif()
    add_test(NAME gf2_rank COMMAND cldiff_gf2_rank)

    add_executable(cldiff_cryptanalysis tests/cldiff_cryptanalysis.cpp)
    target_link_libraries(cldiff_cryptanalysis PRIVATE cldiffrt Threads::Threads)
    set_target_properties(cldiff_cryptanalysis PROPERTIES CXX_STANDARD 20)
    if(NOT MSVC)
        target_compile_options(cldiff_cryptanalysis PRIVATE -O2 -Wall -Wextra)
    endif()
    add_test(NAME cryptanalysis COMMAND cldiff_cryptanalysis)

    # --- freestanding (-ffreestanding -nostdinc) verification ---
    add_test(
        NAME freestanding
        COMMAND ${CMAKE_COMMAND} -E env
                CC=${CMAKE_C_COMPILER}
                CXX=${CMAKE_CXX_COMPILER}
                sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/freestanding_check.sh
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()
