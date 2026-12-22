cmake_minimum_required(VERSION 3.20)

project(Redline
    VERSION 0.1.0
    DESCRIPTION "Redline: an in-house game engine"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Put every .exe and .dll in one folder so things just run.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Third-party libraries are downloaded automatically the first time you configure.
include(cmake/Dependencies.cmake)
# Free (CC0) textures and models, downloaded once into bin/assets.
include(cmake/Assets.cmake)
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

add_subdirectory(engine)   # the reusable engine library
add_subdirectory(game)     # the game / sandbox that uses it
add_subdirectory(tests)    # headless checks
add_subdirectory(loaded_deck) # Loaded Deck: a separate casino game on the same engine

# In a Visual Studio solution, make the sandbox the project that runs on F5.
set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT RedlineSandbox)
