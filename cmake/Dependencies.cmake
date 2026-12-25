# Downloads third-party libraries at configure time, so a fresh clone builds
# with nothing installed except Visual Studio (or any C++20 compiler + CMake).
include(FetchContent)

# GLFW: creates the window, the OpenGL context, and reads keyboard/mouse.
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
# Linux only: build for X11 (also runs under XWayland), skipping extra Wayland tools.
set(GLFW_BUILD_WAYLAND  OFF CACHE BOOL "")
FetchContent_Declare(glfw
    URL https://github.com/glfw/glfw/releases/download/3.4/glfw-3.4.zip
    URL_HASH SHA256=b5ec004b2712fd08e8861dc271428f048775200a2df719ccf575143ba749a3e9
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

# GLM: vector / matrix math (header-only). The release zip holds a single
# "glm/" folder, so we unpack it ourselves to keep #include <glm/...> working.
FetchContent_Declare(glm
    URL https://github.com/g-truc/glm/releases/download/1.0.1/glm-1.0.1-light.zip
    URL_HASH SHA256=9a995de4da09723bd33ef194e6b79818950e5a8f2e154792f02e4615277cfb8d
    DOWNLOAD_NO_EXTRACT TRUE)

# Jolt Physics: rigid bodies, the character controller, ragdolls (and later,
# vehicles). MIT licensed. Only its CPU code is built: no GPU compute, no
# debug renderer, no extra SDKs needed.
set(JPH_USE_DX12                     OFF CACHE BOOL "" FORCE)
set(JPH_USE_VK                       OFF CACHE BOOL "" FORCE)
set(JPH_USE_MTL                      OFF CACHE BOOL "" FORCE)
set(JPH_USE_CPU_COMPUTE              OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY  OFF CACHE BOOL "" FORCE) # match the rest of the game (/MD)
set(ENABLE_ALL_WARNINGS              OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION     OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL                   OFF CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM             OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE    OFF CACHE BOOL "" FORCE)
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED                 ON  CACHE BOOL "" FORCE) # the game uses RTTI; keep both sides the same
set(CPP_EXCEPTIONS_ENABLED           ON  CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS           OFF CACHE BOOL "" FORCE)
set(USE_AVX512                       OFF CACHE BOOL "" FORCE)
# The same results on every processor: Jolt's fast reciprocal square roots (rsqrtss, in its contact solver and soft
# bodies) differ in the last bits between Intel and AMD, so a run on one drifted from a run on the other a second or
# so into a busy scene (PR 343's per-system checksums: the physics cars parted first), and checks failed only on some
# machines. This also leaves out fused multiply-adds inside Jolt (a few per cent of the physics step at most).
set(CROSS_PLATFORM_DETERMINISTIC     ON  CACHE BOOL "" FORCE)
FetchContent_Declare(JoltPhysics
    URL https://github.com/jrouwe/JoltPhysics/archive/refs/tags/v5.7.0.zip
    SOURCE_SUBDIR Build
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

# miniaudio: plays sound (WASAPI on Windows, ALSA/PulseAudio on Linux, Core Audio on macOS).
# One header, public domain. Only the header is downloaded; engine/src/audio/miniaudio.c builds it.
FetchContent_Declare(miniaudio
    URL https://raw.githubusercontent.com/mackron/miniaudio/0.11.22/miniaudio.h
    URL_HASH SHA256=9019743287e443c55e5737a7297f38e5e358561701d6db2d905afb114390c410
    DOWNLOAD_NO_EXTRACT TRUE)

FetchContent_MakeAvailable(glfw glm JoltPhysics miniaudio)

set(GLM_INCLUDE_ROOT ${CMAKE_BINARY_DIR}/_deps/glm-headers)
if(NOT EXISTS ${GLM_INCLUDE_ROOT}/glm/glm.hpp)
    file(ARCHIVE_EXTRACT INPUT ${glm_SOURCE_DIR}/glm-1.0.1-light.zip DESTINATION ${GLM_INCLUDE_ROOT})
endif()
add_library(glm_headers INTERFACE)
add_library(glm::glm ALIAS glm_headers)
target_include_directories(glm_headers SYSTEM INTERFACE ${GLM_INCLUDE_ROOT})
