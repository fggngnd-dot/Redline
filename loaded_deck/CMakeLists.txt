# Loaded Deck: a casino on a ship in a storm. A separate game on the Redline
# engine; it uses RedlineGame only for its people (bodies, clothes, motion).
add_library(LoadedDeckCore STATIC
    src/Core.h
    src/Roulette.cpp src/Roulette.h
    src/Ship.cpp src/Ship.h
    src/TableDice.cpp src/TableDice.h
    src/Tables.cpp src/Tables.h
    src/tokyo/Signs.cpp src/tokyo/Signs.h
)
target_include_directories(LoadedDeckCore PUBLIC src)
target_link_libraries(LoadedDeckCore PUBLIC Redline::Engine)

# Headless: is every game fair when she's level, and does it lean when she does?
add_executable(LoadedDeckChecks tests/DeckChecks.cpp)
target_link_libraries(LoadedDeckChecks PRIVATE LoadedDeckCore)

# Headless: every sign reads its data and fits its size.
add_executable(LoadedDeckSignChecks tests/SignChecks.cpp)
target_link_libraries(LoadedDeckSignChecks PRIVATE LoadedDeckCore)

# Pictures of the signs, to look one over after a change.
add_executable(LoadedDeckSigns tools/signs/SignSheet.cpp)
target_link_libraries(LoadedDeckSigns PRIVATE LoadedDeckCore)
target_compile_definitions(LoadedDeckSigns PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_definitions(LoadedDeckSignChecks PRIVATE _CRT_SECURE_NO_WARNINGS)

# The game's own files, copied beside it as assets/deck/...
file(GLOB_RECURSE _deck_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
foreach(_file IN LISTS _deck_files)
    file(RELATIVE_PATH _rel "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${_file}")
    configure_file("${_file}" "${CMAKE_BINARY_DIR}/bin/assets/deck/${_rel}" COPYONLY)
endforeach()

foreach(_target LoadedDeckCore LoadedDeckChecks LoadedDeckSignChecks LoadedDeckSigns)
    if(MSVC)
        target_compile_options(${_target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${_target} PRIVATE -Wall -Wextra)
    endif()
endforeach()
