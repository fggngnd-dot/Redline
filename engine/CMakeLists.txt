# The Redline engine: a reusable library that every Redline game links against.
add_library(RedlineEngine STATIC
    include/redline/FlyCamera.h
    include/redline/Frustum.h
    include/redline/GL.h
    include/redline/Log.h
    include/redline/Mesh.h
    include/redline/MeshBuilder.h
    include/redline/Renderer.h
    include/redline/Shader.h
    include/redline/Window.h
    include/redline/WorldStreamer.h
    src/FlyCamera.cpp
    src/Frustum.cpp
    src/GL.cpp
    src/Mesh.cpp
    src/MeshBuilder.cpp
    src/Renderer.cpp
    src/Shader.cpp
    src/Shaders.inl
    src/Window.cpp
    src/WorldStreamer.cpp
)
add_library(Redline::Engine ALIAS RedlineEngine)

target_include_directories(RedlineEngine PUBLIC include)
find_package(Threads REQUIRED)
target_link_libraries(RedlineEngine PUBLIC glfw glm::glm Threads::Threads)
target_compile_definitions(RedlineEngine PUBLIC GLM_FORCE_SILENT_WARNINGS)

if(MSVC)
    target_compile_options(RedlineEngine PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(RedlineEngine PRIVATE -Wall -Wextra)
endif()
