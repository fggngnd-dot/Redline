# Farwake: a space game. A separate game on the Redline engine; it uses
# RedlineGame only for its environmental destruction (bond-graph structures).
file(GLOB _core CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(FILTER _core EXCLUDE REGEX "/main\\.cpp$")
add_library(FarwakeCore STATIC ${_core})
target_include_directories(FarwakeCore PUBLIC src)
target_link_libraries(FarwakeCore PUBLIC Redline::Engine RedlineGame)

add_executable(Farwake src/main.cpp)
target_link_libraries(Farwake PRIVATE FarwakeCore)

foreach(_target FarwakeCore Farwake)
    target_compile_definitions(${_target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    if(MSVC)
        target_compile_options(${_target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${_target} PRIVATE -Wall -Wextra)
    endif()
endforeach()
