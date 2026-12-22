# Loaded Deck: a casino on a ship in a storm. A separate game on the Redline
# engine; it uses RedlineGame only for its people (bodies, clothes, motion).
add_library(LoadedDeckCore STATIC
    src/Chohan.cpp src/Chohan.h
    src/Core.h
    src/CupDice.cpp src/CupDice.h
    src/Geo.cpp src/Geo.h
    src/Kit.cpp src/Kit.h
    src/Layout.cpp src/Layout.h
    src/Look.h src/LookFelts.cpp src/LookPrint.cpp src/LookRoom.cpp
    src/Night.cpp src/Night.h
    src/OichoKabu.cpp src/OichoKabu.h
    src/Paint.cpp src/Paint.h
    src/Roulette.cpp src/Roulette.h
    src/Ship.cpp src/Ship.h
    src/Stud.cpp src/Stud.h
    src/TableDice.cpp src/TableDice.h
    src/Tables.cpp src/Tables.h
    src/tokyo/Buildings.cpp src/tokyo/Streets.cpp src/tokyo/Wall.cpp src/tokyo/Wall.h
    src/tokyo/City.cpp src/tokyo/City.h src/tokyo/Finishes.cpp
)
target_include_directories(LoadedDeckCore PUBLIC src)
target_link_libraries(LoadedDeckCore PUBLIC Redline::Engine)

# Headless: is every game fair when she's level, and does it lean when she does?
add_executable(LoadedDeckChecks tests/DeckChecks.cpp)
target_link_libraries(LoadedDeckChecks PRIVATE LoadedDeckCore)

add_executable(LoadedDeck src/main.cpp src/tokyo/CityView.cpp src/tokyo/CityView.h)
target_link_libraries(LoadedDeck PRIVATE LoadedDeckCore RedlineGame)
target_compile_definitions(LoadedDeck PRIVATE _CRT_SECURE_NO_WARNINGS)

# The game's own files, copied beside it as assets/deck/...
file(GLOB_RECURSE _deck_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
foreach(_file IN LISTS _deck_files)
    file(RELATIVE_PATH _rel "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${_file}")
    configure_file("${_file}" "${CMAKE_BINARY_DIR}/bin/assets/deck/${_rel}" COPYONLY)
endforeach()

foreach(_target LoadedDeckCore LoadedDeck LoadedDeckChecks)
    if(MSVC)
        target_compile_options(${_target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${_target} PRIVATE -Wall -Wextra)
    endif()
endforeach()

# The same for cho-han, oicho-kabu and stud.
add_executable(LoadedDeckHouseChecks tests/HouseChecks.cpp)
target_link_libraries(LoadedDeckHouseChecks PRIVATE LoadedDeckCore)
if(MSVC)
    target_compile_options(LoadedDeckHouseChecks PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(LoadedDeckHouseChecks PRIVATE -Wall -Wextra)
endif()
