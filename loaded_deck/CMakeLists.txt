# Loaded Deck: a casino on a ship in a storm. A separate game on the Redline
# engine; it uses RedlineGame only for its people (bodies, clothes, motion).
add_library(LoadedDeckCore STATIC
    src/Core.h
    src/Roulette.cpp src/Roulette.h
    src/Ship.cpp src/Ship.h
    src/TableDice.cpp src/TableDice.h
    src/Tables.cpp src/Tables.h
)
target_include_directories(LoadedDeckCore PUBLIC src)
target_link_libraries(LoadedDeckCore PUBLIC Redline::Engine)

# Headless: is every game fair when she's level, and does it lean when she does?
add_executable(LoadedDeckChecks tests/DeckChecks.cpp)
target_link_libraries(LoadedDeckChecks PRIVATE LoadedDeckCore)

foreach(_target LoadedDeckCore LoadedDeckChecks)
    if(MSVC)
        target_compile_options(${_target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${_target} PRIVATE -Wall -Wextra)
    endif()
endforeach()

# Headless: does the engine read the landmarks (tools/blender/make_tokyo_landmarks.py) whole?
add_executable(LandmarkChecks EXCLUDE_FROM_ALL tests/LandmarkChecks.cpp)
target_link_libraries(LandmarkChecks PRIVATE Redline::Engine)
