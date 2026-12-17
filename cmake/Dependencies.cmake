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

FetchContent_MakeAvailable(glfw glm)

set(GLM_INCLUDE_ROOT ${CMAKE_BINARY_DIR}/_deps/glm-headers)
if(NOT EXISTS ${GLM_INCLUDE_ROOT}/glm/glm.hpp)
    file(ARCHIVE_EXTRACT INPUT ${glm_SOURCE_DIR}/glm-1.0.1-light.zip DESTINATION ${GLM_INCLUDE_ROOT})
endif()
add_library(glm_headers INTERFACE)
add_library(glm::glm ALIAS glm_headers)
target_include_directories(glm_headers SYSTEM INTERFACE ${GLM_INCLUDE_ROOT})
