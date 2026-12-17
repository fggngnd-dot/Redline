# Redline Sandbox: a test bed that uses the engine. Fly around a generated city.
add_executable(RedlineSandbox
    src/main.cpp
    src/Random.h
    src/World.cpp
    src/World.h
    src/WorldMeshes.cpp
    src/WorldMeshes.h
)
target_link_libraries(RedlineSandbox PRIVATE Redline::Engine)

if(MSVC)
    target_compile_options(RedlineSandbox PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(RedlineSandbox PRIVATE -Wall -Wextra)
endif()
