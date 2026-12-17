# Redline Sandbox: a test bed that uses the engine. Walk (or fly) around a generated world.
add_executable(RedlineSandbox
    src/main.cpp
    src/HumanBody.cpp
    src/HumanBody.h
    src/Animation.cpp
    src/Animation.h
    src/CarAudio.cpp
    src/CarAudio.h
    src/CarModels.cpp
    src/CarModels.h
    src/Cars.cpp
    src/Cars.h
    src/ChaseCamera.cpp
    src/ChaseCamera.h
    src/CharacterMeshes.cpp
    src/CharacterMeshes.h
    src/Player.cpp
    src/Player.h
    src/Props.cpp
    src/Props.h
    src/Random.h
    src/GroundMeshes.cpp
    src/GroundMeshes.h
    src/Island.cpp
    src/Island.h
    src/Landmarks.cpp
    src/Landmarks.h
    src/ShyTown.cpp
    src/ShyTown.h
    src/Signs.cpp
    src/Signs.h
    src/Simulation.cpp
    src/Simulation.h
    src/StreetProps.cpp
    src/StreetProps.h
    src/Surfaces.cpp
    src/Surfaces.h
    src/ThirdPersonCamera.cpp
    src/ThirdPersonCamera.h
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
