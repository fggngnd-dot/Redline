cmake_minimum_required(VERSION 3.20)

project(Redline
    VERSION 0.1.0
    DESCRIPTION "Redline: an in-house game engine"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# MSVC's RelWithDebInfo (the x64-release preset everyone plays) defaults to /Ob1, which
# only inlines functions marked inline: templates, lambdas passed to algorithms and most of
# glm stay real calls, and procedural code (furnishing, clutter, city building) ran
# several times slower than the same Release code under GCC. /Ob2 inlines like /O2 should.
if(MSVC)
    foreach(lang C CXX)
        string(REPLACE "/Ob1" "/Ob2" CMAKE_${lang}_FLAGS_RELWITHDEBINFO "${CMAKE_${lang}_FLAGS_RELWITHDEBINFO}")
    endforeach()
endif()
# main.cpp (the sandbox's options, start-up and frame loop) has outgrown the 65,279 sections an
# MSVC object file may hold (C1128); /bigobj lifts that limit (GCC and Clang have none).
if(MSVC)
    add_compile_options(/bigobj)
endif()

# Put every .exe and .dll in one folder so things just run.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Third-party libraries are downloaded automatically the first time you configure.
include(cmake/Dependencies.cmake)
# Link-time and profile-guided optimisation (the x64-ship preset), after the libraries above.
include(cmake/Optimize.cmake)
# Free (CC0) textures and models, downloaded once into bin/assets.
include(cmake/Assets.cmake)
# The hand-built furniture, from private storage with your own GitHub sign-in (left out without it).
include(cmake/FurniturePacks.cmake)
# Motion capture clips (kept in the repository), copied next to the game.
include(cmake/Motion.cmake)
# Recorded sounds (FLAC), next to the game.
include(cmake/Sounds.cmake)
include(cmake/Boats.cmake)
# Missions (plain-text mission files), next to the game.
include(cmake/Missions.cmake)
include(cmake/Handling.cmake)
include(cmake/Population.cmake)
include(cmake/RepoAssets.cmake)
include(cmake/VehiclePacks.cmake) # vvslov's vehicles, from the private Redline-Vehicles (needs a GitHub sign-in)
include(cmake/PropPacks.cmake) # vvslov's street props, from the private Redline-Environment-Props (same sign-in)

# The headless checks. Off in the x64-ship preset: with link-time optimisation every check
# would redo the whole-program step when it links (minutes each, ~90 of them).
if(REDLINE_LTO)
    set(_checks_default OFF)
else()
    set(_checks_default ON)
endif()
option(REDLINE_BUILD_CHECKS "Build the headless checks (tests/)" ${_checks_default})
add_subdirectory(engine)   # the reusable engine library
add_subdirectory(game)     # the game / sandbox that uses it
if(REDLINE_BUILD_CHECKS)
    add_subdirectory(tests)    # headless checks
endif()

foreach(_t RedlineEngine meshoptimizer RedlineGame RedlineMain RedlineSandbox RedlineTimeTravel)
    redline_pgo_target(${_t})
endforeach()

# In a Visual Studio solution, make the sandbox the project that runs on F5.
set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT RedlineSandbox)
