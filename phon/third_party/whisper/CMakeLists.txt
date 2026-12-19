# ======================================================================================
# Vendored whisper.cpp (v1.9.6, ggml 1.0.0) for Phonometrica — CPU-only, no network deps.
#
# This file builds the minimum subset needed for speech-to-text inference:
#   * ggml-base : core tensor ops (ggml, ggml-alloc, ggml-backend, ggml-opt, gguf, ...)
#   * ggml-cpu  : CPU backend (generic + x86 / ARM SIMD kernels, repack, AMX, tiled)
#   * ggml      : backend registry (statically links ggml-cpu via GGML_USE_CPU)
#   * whisper   : whisper.cpp itself, links to ggml
#
# Only the CPU backend is included. Metal/CUDA/Vulkan/OpenCL/BLAS/SYCL/RPC/... are
# intentionally omitted — re-enabling any of them means pulling additional source files
# and adjusting this file. OpenMP (optional upstream) is off: ggml uses its own thread
# pool. llamafile's sgemm (opt-in upstream via GGML_LLAMAFILE; ggml/src/ggml-cpu/llamafile,
# copied from the same tag) is on: it multiplies f32 and f16 matrices several times faster than
# the built-in dot products, which matters for the speaker embedding model.
#
# Upstream source: https://github.com/ggml-org/whisper.cpp  (tag v1.9.6, MIT License)
# ======================================================================================

set(WHISPER_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")

set(PHON_WHISPER_VERSION "1.9.6")
set(PHON_GGML_VERSION    "1.0.0")

# POSIX visibility macros. Upstream applies these at ggml/src directory scope via
# add_compile_definitions, so every source file in every target (ggml-base, ggml-cpu,
# ggml) sees them. We do the same. The CPU backend specifically needs _GNU_SOURCE on
# Linux to expose CPU_ZERO / CPU_SET from <sched.h>.
if(CMAKE_SYSTEM_NAME MATCHES "OpenBSD")
    add_compile_definitions(_XOPEN_SOURCE=700)
else()
    add_compile_definitions(_XOPEN_SOURCE=600)
endif()
if(CMAKE_SYSTEM_NAME MATCHES "Linux|Android")
    add_compile_definitions(_GNU_SOURCE)
endif()
if(APPLE OR CMAKE_SYSTEM_NAME MATCHES "iOS|tvOS|DragonFly")
    add_compile_definitions(_DARWIN_C_SOURCE)
endif()
if(CMAKE_SYSTEM_NAME MATCHES "FreeBSD")
    add_compile_definitions(__BSD_VISIBLE)
endif()
if(WIN32)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

# Target CPU family, mirroring upstream's ggml_get_system_arch(). Only x86 and ARM get
# their SIMD kernel sources; anything else uses ggml's generic fallbacks.
if(MSVC)
    string(TOLOWER "${CMAKE_GENERATOR_PLATFORM}" _phon_gen_platform)
else()
    set(_phon_gen_platform "")
endif()
if(CMAKE_OSX_ARCHITECTURES STREQUAL "arm64" OR _phon_gen_platform STREQUAL "arm64" OR
   (NOT CMAKE_OSX_ARCHITECTURES AND NOT _phon_gen_platform AND
    CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm.*|ARM64)$"))
    set(PHON_GGML_ARCH "ARM")
elseif(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64" OR
       _phon_gen_platform MATCHES "^(x86_64|i686|amd64|x64|win32)$" OR
       (NOT CMAKE_OSX_ARCHITECTURES AND NOT _phon_gen_platform AND
        CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|i686|AMD64|amd64)$"))
    set(PHON_GGML_ARCH "x86")
else()
    set(PHON_GGML_ARCH "generic")
endif()

# MSVC: upstream silences a handful of noisy conversion warnings and compiles as UTF-8.
set(PHON_GGML_MSVC_OPTIONS
    /wd4005 /wd4244 /wd4267 /wd4305 /wd4566 /wd4996 /wd4702
    "$<$<COMPILE_LANGUAGE:C>:/utf-8>"
    "$<$<COMPILE_LANGUAGE:CXX>:/utf-8>"
)

# ---- ggml-base -----------------------------------------------------------------------
# Core library: tensor ops, allocator, backend abstraction, quantization, optimizer, gguf.

# ggml.c includes a generated "ggml-version.h".
set(GGML_VERSION      "${PHON_GGML_VERSION}")
set(GGML_BUILD_COMMIT "whisper.cpp-v${PHON_WHISPER_VERSION}")
configure_file(${WHISPER_ROOT}/ggml/src/ggml-version.h.in
               ${CMAKE_CURRENT_BINARY_DIR}/ggml-version.h @ONLY)

add_library(ggml-base STATIC
    ${WHISPER_ROOT}/ggml/src/ggml.c
    ${WHISPER_ROOT}/ggml/src/ggml.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-alloc.c
    ${WHISPER_ROOT}/ggml/src/ggml-backend.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-backend-meta.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-opt.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-threading.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-quants.c
    ${WHISPER_ROOT}/ggml/src/gguf.cpp
)

set_property(TARGET ggml-base PROPERTY POSITION_INDEPENDENT_CODE ON)
target_compile_features(ggml-base PRIVATE c_std_11 cxx_std_17)

target_include_directories(ggml-base
    PUBLIC  ${WHISPER_ROOT}/ggml/include
    PRIVATE ${WHISPER_ROOT}/ggml/src
            ${CMAKE_CURRENT_BINARY_DIR}
)

if(WIN32)
    # Workaround for MSVC STL's constexpr mutex constructor (see upstream CMakeLists).
    target_compile_definitions(ggml-base PRIVATE _DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR)
endif()

# pthreads + libm.
find_package(Threads REQUIRED)
target_link_libraries(ggml-base PUBLIC Threads::Threads)
find_library(MATH_LIBRARY m)
if(MATH_LIBRARY)
    target_link_libraries(ggml-base PRIVATE m)
endif()

# ---- ggml-cpu ------------------------------------------------------------------------
# CPU backend. The AMX subdir is always compiled but internally gated on __AMX_*__ macros,
# so it's effectively empty on non-Sapphire-Rapids machines.

set(PHON_GGML_CPU_SOURCES
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/ggml-cpu.c
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/ggml-cpu.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/repack.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/hbm.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/quants.c
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/traits.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/amx/amx.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/amx/mmq.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/tiled/tiled.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/tiled/tiled-kernel.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/binary-ops.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/unary-ops.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/vec.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-cpu/ops.cpp
)
if(PHON_GGML_ARCH STREQUAL "ARM")
    list(APPEND PHON_GGML_CPU_SOURCES
        ${WHISPER_ROOT}/ggml/src/ggml-cpu/arch/arm/quants.c
        ${WHISPER_ROOT}/ggml/src/ggml-cpu/arch/arm/repack.cpp
    )
elseif(PHON_GGML_ARCH STREQUAL "x86")
    list(APPEND PHON_GGML_CPU_SOURCES
        ${WHISPER_ROOT}/ggml/src/ggml-cpu/arch/x86/quants.c
        ${WHISPER_ROOT}/ggml/src/ggml-cpu/arch/x86/repack.cpp
    )
endif()

# Tiled matrix products from llamafile (upstream's GGML_LLAMAFILE=ON). They round differently from the built-in
# dot products, so a transcription can differ by a word here and there; turn them off to reproduce older output.
option(PHON_GGML_LLAMAFILE "Use llamafile's matrix products in ggml's CPU backend" ON)
if(PHON_GGML_LLAMAFILE)
    list(APPEND PHON_GGML_CPU_SOURCES ${WHISPER_ROOT}/ggml/src/ggml-cpu/llamafile/sgemm.cpp)
endif()

add_library(ggml-cpu STATIC ${PHON_GGML_CPU_SOURCES})

set_property(TARGET ggml-cpu PROPERTY POSITION_INDEPENDENT_CODE ON)
target_compile_features(ggml-cpu PRIVATE c_std_11 cxx_std_17)

target_include_directories(ggml-cpu
    PRIVATE ${WHISPER_ROOT}/ggml/include
            ${WHISPER_ROOT}/ggml/src
            ${WHISPER_ROOT}/ggml/src/ggml-cpu
)

# Runtime weight repacking of Q4_0/Q8_0 etc. into SIMD-friendly layouts (upstream default).
target_compile_definitions(ggml-cpu PRIVATE GGML_USE_CPU_REPACK)

if(PHON_GGML_LLAMAFILE)
    target_compile_definitions(ggml-cpu PRIVATE GGML_USE_LLAMAFILE)
endif()

target_link_libraries(ggml-cpu PRIVATE ggml-base)

# Architecture flags. By default, the kernels target a baseline that most computers support, not the CPU of the machine
# that builds them: a release must run everywhere, and -march=native made one that crashed on any older CPU.
#   * x86 (Linux, Windows, Intel Macs): AVX2, FMA, F16C and BMI2, i.e. most CPUs since 2013. The application checks for
#     AVX2 before it runs a model (PHON_GGML_NEEDS_AVX2, see phon/application/speech_cpu.hpp).
#   * Apple silicon: the M1. Other ARM systems: the compiler's baseline (ARMv8 with NEON).
# PHON_GGML_NATIVE=ON targets the host CPU instead: faster on recent ones, but never for a binary that is distributed.
option(PHON_GGML_NATIVE "Compile ggml's CPU kernels for the CPU of this computer (not for distribution)" OFF)
set(PHON_GGML_ARCH_FLAGS "")
include(CheckCXXCompilerFlag)
if(PHON_GGML_NATIVE AND NOT MSVC)
    check_cxx_compiler_flag(-mcpu=native HAS_MCPU_NATIVE)
    check_cxx_compiler_flag(-march=native HAS_MARCH_NATIVE)
    if(HAS_MCPU_NATIVE AND PHON_GGML_ARCH STREQUAL "ARM")
        set(PHON_GGML_ARCH_FLAGS -mcpu=native)
    elseif(HAS_MARCH_NATIVE)
        set(PHON_GGML_ARCH_FLAGS -march=native)
    endif()
elseif(PHON_GGML_ARCH STREQUAL "x86")
    if(MSVC)
        # Implies FMA and F16C, which ggml-cpu-impl.h defines for MSVC. Without it, MSVC compiles plain SSE2 code.
        set(PHON_GGML_ARCH_FLAGS /arch:AVX2)
    else()
        set(PHON_GGML_ARCH_FLAGS -msse4.2 -mavx2 -mfma -mf16c -mbmi2)
    endif()
    target_compile_definitions(ggml-cpu PUBLIC PHON_GGML_NEEDS_AVX2=1)
elseif(PHON_GGML_ARCH STREQUAL "ARM" AND APPLE)
    check_cxx_compiler_flag(-mcpu=apple-m1 HAS_MCPU_APPLE_M1)
    if(HAS_MCPU_APPLE_M1)
        set(PHON_GGML_ARCH_FLAGS -mcpu=apple-m1)
    endif()
endif()
target_compile_options(ggml-cpu PRIVATE ${PHON_GGML_ARCH_FLAGS})
message(STATUS "ggml CPU kernels: ${PHON_GGML_ARCH}, flags: ${PHON_GGML_ARCH_FLAGS}")

# On Apple platforms, link Accelerate for the BLAS-adjacent routines ggml-cpu uses
# when GGML_USE_ACCELERATE is defined. Off by default; opt-in via WHISPER_ACCELERATE.
if(APPLE AND WHISPER_ACCELERATE)
    find_library(ACCELERATE_FRAMEWORK Accelerate)
    if(ACCELERATE_FRAMEWORK)
        target_compile_definitions(ggml-cpu PRIVATE GGML_USE_ACCELERATE
                                                     ACCELERATE_NEW_LAPACK
                                                     ACCELERATE_LAPACK_ILP64)
        target_link_libraries(ggml-cpu PRIVATE ${ACCELERATE_FRAMEWORK})
    endif()
endif()

# ---- ggml (backend registry) ---------------------------------------------------------

add_library(ggml STATIC
    ${WHISPER_ROOT}/ggml/src/ggml-backend-dl.cpp
    ${WHISPER_ROOT}/ggml/src/ggml-backend-reg.cpp
)

set_property(TARGET ggml PROPERTY POSITION_INDEPENDENT_CODE ON)
target_compile_features(ggml PRIVATE cxx_std_17)

target_include_directories(ggml
    PUBLIC  ${WHISPER_ROOT}/ggml/include
    PRIVATE ${WHISPER_ROOT}/ggml/src
)

# GGML_USE_CPU tells ggml-backend-reg to compile in the CPU backend registration path.
target_compile_definitions(ggml PUBLIC GGML_USE_CPU)

target_link_libraries(ggml PUBLIC ggml-base ggml-cpu)

# ggml-backend-dl uses dlopen/dlclose when loading dynamic backends — but we have none,
# so we still need libdl on Linux for the symbols to resolve.
if(CMAKE_SYSTEM_NAME MATCHES "Linux")
    target_link_libraries(ggml PRIVATE dl)
endif()

# ---- whisper -------------------------------------------------------------------------

add_library(whisper STATIC
    ${WHISPER_ROOT}/src/whisper.cpp
    # Apple Neural Engine glue: compiled unconditionally upstream, a no-op except on
    # Apple Silicon (where it only dlopen()s an optional runtime).
    ${WHISPER_ROOT}/src/aneforge/whisper-aneforge.cpp
)

set_property(TARGET whisper PROPERTY POSITION_INDEPENDENT_CODE ON)
target_compile_features(whisper PUBLIC cxx_std_11)
target_compile_features(whisper PRIVATE cxx_std_17)

target_include_directories(whisper
    PUBLIC  ${WHISPER_ROOT}/include
    PRIVATE ${WHISPER_ROOT}/src
            ${WHISPER_ROOT}/ggml/include
)

target_compile_definitions(whisper PRIVATE WHISPER_VERSION="${PHON_WHISPER_VERSION}")

target_link_libraries(whisper PUBLIC ggml)

if(MSVC)
    foreach(_t ggml-base ggml-cpu ggml whisper)
        target_compile_options(${_t} PRIVATE ${PHON_GGML_MSVC_OPTIONS})
    endforeach()
endif()
