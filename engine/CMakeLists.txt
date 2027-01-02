# The Redline engine: a reusable library that every Redline game links against.
add_library(RedlineEngine STATIC
    include/redline/Clouds.h
    include/redline/Clusters.h
    include/redline/FlyCamera.h
    include/redline/Font.h
    include/redline/Crash.h
    include/redline/DiskCache.h
    include/redline/Frustum.h
    include/redline/Graphics.h
    include/redline/Photometry.h
    include/redline/Log.h
    include/redline/anim/MotionClip.h
    include/redline/anim/PoseBlend.h
    include/redline/anim/Skeleton.h
    include/redline/Mesh.h
    include/redline/MeshBuilder.h
    include/redline/Model.h
    include/redline/Overlay.h
    include/redline/Profiler.h
    include/redline/Renderer.h
    include/redline/Skinning.h
    include/redline/Speech.h
    include/redline/Textures.h
    include/redline/Window.h
    include/redline/WorldStreamer.h
    include/redline/StreamRequests.h
    include/redline/Parallel.h
    include/redline/VideoMemoryBudget.h
    include/redline/RangeAllocator.h
    src/Clouds.cpp
    src/SmokeVolumes.cpp
    src/Clusters.cpp
    src/Neon.cpp
    src/FlyCamera.cpp
    src/Font.cpp
    src/Crash.cpp
    src/DiskCache.cpp
    src/Log.cpp
    src/Frustum.cpp
    src/LocalLights.cpp
    src/Graphics.cpp
    src/Photometry.cpp
    src/Image.cpp
    src/Mesh.cpp
    src/MeshBuilder.cpp
    src/Model.cpp
    src/Overlay.cpp
    src/Parallel.cpp
    src/Profiler.cpp
    src/Occlusion.cpp
    src/Skinning.cpp
    src/platform/Speech.cpp
    src/Textures.cpp
    src/TextureUse.cpp
    src/Window.cpp
    src/WorldStreamer.cpp
    src/StreamRequests.cpp
    src/VideoMemoryBudget.cpp
    src/ProcessMemory.cpp
    # Physics (Jolt): bodies, collision streaming, characters, ragdolls
    include/redline/physics/CharacterController.h
    include/redline/physics/Coupling.h
    include/redline/physics/CollisionStreamer.h
    include/redline/physics/Humanoid.h
    include/redline/physics/PhysicsWorld.h
    src/physics/CharacterController.cpp
    src/physics/Coupling.cpp
    src/physics/CollisionStreamer.cpp
    src/physics/Humanoid.cpp
    src/anim/MotionClip.cpp
    src/anim/PoseBlend.cpp
    src/anim/Skeleton.cpp
    src/physics/PhysicsWorld.cpp
    include/redline/physics/Vehicle.h
    src/physics/Vehicle.cpp
    # Sound
    include/redline/Audio.h
    src/audio/Audio.cpp
    include/redline/SoundBank.h
    src/audio/SoundBank.cpp
    src/audio/Acoustics.cpp
    src/audio/Reverb.cpp
    include/redline/Music.h
    src/audio/Music.cpp
    include/redline/AudioStream.h
    src/audio/AudioStream.cpp
    src/audio/miniaudio.c
    # OpenGL renderer (all platforms; the fallback on Windows)
    src/gl/GL.cpp
    src/gl/GL.h
    src/gl/GLRenderer.cpp
    src/gl/GLRenderer.h
    src/gl/GLShaders.inl
    src/gl/Shader.cpp
    src/gl/Shader.h
)
add_library(Redline::Engine ALIAS RedlineEngine)

# meshoptimizer (MIT, Arseny Kapoulkine; v1.3 copied into third_party so a
# fresh clone needs no download): cuts big meshes into clusters for virtual
# geometry (redline/Clusters.h), and later their levels of detail.
file(GLOB REDLINE_MESHOPT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/meshoptimizer/*.cpp)
add_library(meshoptimizer STATIC ${REDLINE_MESHOPT_SOURCES})
target_include_directories(meshoptimizer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/meshoptimizer)
target_link_libraries(RedlineEngine PRIVATE meshoptimizer)

# Direct3D 12 renderer (Windows). Everything it needs ships with Windows 10/11
# and the Windows SDK that Visual Studio installs: nothing extra to download.
option(REDLINE_D3D12 "Build the Direct3D 12 renderer (Windows only)" ON)
set(REDLINE_SHADER_BAKE OFF CACHE INTERNAL "Bake D3D12 shaders after each build")
if(WIN32 AND REDLINE_D3D12)
    target_sources(RedlineEngine PRIVATE
        src/d3d12/D3D12Renderer.cpp
        src/d3d12/D3D12Renderer.h
        src/d3d12/D3D12Shaders.inl
        src/d3d12/GpuMemory.cpp
        src/d3d12/GpuMemory.h
        src/d3d12/D3D12CloudShaders.inl
    )
    target_compile_definitions(RedlineEngine PRIVATE REDLINE_HAS_D3D12)
    target_link_libraries(RedlineEngine PRIVATE d3d12 dxgi d3dcompiler)
    # Shader Model 6: DXC fetched from NuGet (see cmake/Dxc.cmake); FXC / 5.0 without it.
    include(${CMAKE_SOURCE_DIR}/cmake/Dxc.cmake)
    set(REDLINE_SHADER_BAKE ${REDLINE_DXC_FOUND} CACHE INTERNAL "Bake D3D12 shaders after each build")
    if(REDLINE_DXC_FOUND)
        target_sources(RedlineEngine PRIVATE src/d3d12/DxcCompiler.cpp src/d3d12/DxcCompiler.h)
        target_include_directories(RedlineEngine PRIVATE ${REDLINE_DXC_INCLUDE})
        target_compile_definitions(RedlineEngine PRIVATE REDLINE_HAS_DXC)
    endif()
    # DirectStorage (texture cache straight into video memory, GDeflate on the GPU):
    # fetched from NuGet (see cmake/DirectStorage.cmake), loaded at run time.
    include(${CMAKE_SOURCE_DIR}/cmake/DirectStorage.cmake)
    target_sources(RedlineEngine PRIVATE src/d3d12/DirectStorage.cpp src/d3d12/DirectStorage.h)
    if(REDLINE_DIRECTSTORAGE_FOUND)
        target_include_directories(RedlineEngine PRIVATE ${REDLINE_DIRECTSTORAGE_INCLUDE})
        target_compile_definitions(RedlineEngine PRIVATE REDLINE_HAS_DIRECTSTORAGE)
    endif()
    # DLSS: NVIDIA Streamline fetched from NVIDIA's GitHub (see cmake/Streamline.cmake).
    # Streamline.cpp always builds; without the SDK it says DLSS isn't available.
    include(${CMAKE_SOURCE_DIR}/cmake/Streamline.cmake)
    target_sources(RedlineEngine PRIVATE src/d3d12/Streamline.cpp src/d3d12/Streamline.h)
    if(REDLINE_STREAMLINE_FOUND)
        target_include_directories(RedlineEngine PRIVATE ${REDLINE_STREAMLINE_INCLUDE})
        target_compile_definitions(RedlineEngine PRIVATE REDLINE_HAS_STREAMLINE)
    endif()
    # FSR: AMD FidelityFX's upscaler for cards without DLSS (see cmake/Fsr.cmake).
    # Fsr.cpp always builds; without the SDK it says FSR isn't available.
    include(${CMAKE_SOURCE_DIR}/cmake/Fsr.cmake)
    target_sources(RedlineEngine PRIVATE src/d3d12/Fsr.cpp src/d3d12/Fsr.h)
    if(REDLINE_FSR_FOUND)
        target_include_directories(RedlineEngine PRIVATE ${REDLINE_FSR_INCLUDE})
        target_compile_definitions(RedlineEngine PRIVATE REDLINE_HAS_FSR)
    endif()
endif()

if(WIN32)
    target_link_libraries(RedlineEngine PRIVATE ole32) # menu narration (Windows speech, SAPI)
    target_link_libraries(RedlineEngine PRIVATE dbghelp) # crash reports: minidumps + call stacks
    # <windows.h> (also pulled in by GLFW's native header) otherwise defines
    # min/max macros that break std::min / std::max everywhere.
    target_compile_definitions(RedlineEngine PUBLIC NOMINMAX)
endif()

target_include_directories(RedlineEngine PUBLIC include)
# miniaudio: plays sound (WASAPI on Windows, ALSA/PulseAudio on Linux, Core Audio on macOS). One header, public
# domain, kept in the repo (third_party/miniaudio, see its README); src/audio/miniaudio.c builds it.
target_include_directories(RedlineEngine PRIVATE third_party/miniaudio)
if(MSVC)
    set_source_files_properties(src/audio/miniaudio.c PROPERTIES COMPILE_OPTIONS "/W0")
else()
    set_source_files_properties(src/audio/miniaudio.c PROPERTIES COMPILE_OPTIONS "-w")
    target_link_libraries(RedlineEngine PRIVATE ${CMAKE_DL_LIBS} m)
endif()
find_package(Threads REQUIRED)
target_link_libraries(RedlineEngine PUBLIC glfw glm::glm Jolt Threads::Threads)
target_compile_definitions(RedlineEngine PUBLIC GLM_FORCE_SILENT_WARNINGS)

if(MSVC)
    target_compile_options(RedlineEngine PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /utf-8>)
else()
    target_compile_options(RedlineEngine PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
endif()
