# Loaded Deck: a casino on a ship in a storm. A separate game on the Redline
# engine; it uses RedlineGame only for its people (bodies, clothes, motion).
add_library(LoadedDeckCore STATIC
    src/Chohan.cpp src/Chohan.h
    src/Core.h
    src/CupDice.cpp src/CupDice.h
    src/Geo.cpp src/Geo.h
    src/Habits.cpp src/Habits.h
    src/Kit.cpp src/Kit.h
    src/Layout.cpp src/Layout.h
    src/Look.h src/LookFelts.cpp src/LookPrint.cpp src/LookRoom.cpp
    src/Night.cpp src/Night.h
    src/OichoKabu.cpp src/OichoKabu.h
    src/Pachinko.cpp src/Pachinko.h
    src/Paint.cpp src/Paint.h
    src/Roulette.cpp src/Roulette.h
    src/Ship.cpp src/Ship.h
    src/Stud.cpp src/Stud.h
    src/TableDice.cpp src/TableDice.h
    src/Tables.cpp src/Tables.h
    src/Timetable.cpp src/Timetable.h
    src/tokyo/Buildings.cpp src/tokyo/Streets.cpp src/tokyo/Wall.cpp src/tokyo/Wall.h
    src/tokyo/City.cpp src/tokyo/City.h src/tokyo/Finishes.cpp src/tokyo/Furniture.cpp src/tokyo/Furniture.h src/tokyo/Network.cpp src/tokyo/Network.h src/tokyo/Hoardings.cpp src/tokyo/Hoardings.h
    src/tokyo/Signs.cpp src/tokyo/Signs.h
)
target_include_directories(LoadedDeckCore PUBLIC src)
target_link_libraries(LoadedDeckCore PUBLIC Redline::Engine)

# Headless: is every game fair when she's level, and does it lean when she does?
add_executable(LoadedDeckChecks tests/DeckChecks.cpp)
target_link_libraries(LoadedDeckChecks PRIVATE LoadedDeckCore)

# Headless: do the night's events make sense, on every night?
add_executable(LoadedDeckTimetableChecks tests/TimetableChecks.cpp)
target_link_libraries(LoadedDeckTimetableChecks PRIVATE LoadedDeckCore)

# Headless: every sign reads its data and fits its size.
add_executable(LoadedDeckSignChecks tests/SignChecks.cpp)
target_link_libraries(LoadedDeckSignChecks PRIVATE LoadedDeckCore)

# Pictures of the signs, to look one over after a change.
add_executable(LoadedDeckSigns tools/signs/SignSheet.cpp)
target_link_libraries(LoadedDeckSigns PRIVATE LoadedDeckCore)
target_compile_definitions(LoadedDeckSigns PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_definitions(LoadedDeckSignChecks PRIVATE _CRT_SECURE_NO_WARNINGS)

add_executable(LoadedDeck src/main.cpp src/Priority.cpp src/Priority.h src/Script.cpp src/Script.h src/tokyo/StreetMap.cpp src/tokyo/StreetMap.h src/Sound.cpp src/Sound.h src/Soundscape.cpp src/Soundscape.h src/bay/Bay.cpp src/bay/Bay.h src/bay/Liner.cpp src/bay/Liner.h src/bay/Trip.cpp src/bay/Trip.h
    src/tokyo/CityView.cpp src/tokyo/CityView.h
    src/tokyo/Landmarks.cpp src/tokyo/Landmarks.h src/tokyo/Lender.cpp src/tokyo/Lender.h src/tokyo/Crowd.cpp src/tokyo/Crowd.h src/tokyo/Wheel.cpp src/tokyo/Wheel.h
    src/tokyo/Garage.cpp src/tokyo/Garage.h src/tokyo/Traffic.cpp src/tokyo/Traffic.h
    src/tokyo/Beasts.cpp src/tokyo/Beasts.h src/tokyo/Cast.cpp src/tokyo/Cast.h src/tokyo/StreetProps.cpp src/tokyo/StreetProps.h src/tokyo/StreetLife.cpp src/tokyo/StreetLife.h
    src/Hud.cpp src/Hud.h src/People.cpp src/People.h
    src/Attire.h src/tokyo/Outfitters.cpp src/tokyo/Outfitters.h src/tokyo/Lost.cpp src/tokyo/Lost.h src/tokyo/Happenings.cpp src/tokyo/Happenings.h src/ship/Floor.cpp src/ship/Floor.h src/ship/Regard.cpp src/ship/Regard.h
    src/ship/WaveBook.cpp src/ship/WaveBook.h src/ship/Gestures.cpp src/ship/Gestures.h src/ship/Handwork.cpp src/ship/Handwork.h
    src/ship/Company.cpp src/ship/Company.h src/ship/PumpRoom.cpp src/ship/PumpRoom.h
    src/ship/Aboard.cpp src/ship/Aboard.h src/ship/Games.h src/ship/Props.cpp
    src/ship/Hall.cpp src/ship/Hall.h src/ship/HallShell.cpp src/ship/Stage.h
    src/ship/RouletteTable.cpp src/ship/CrapsTable.cpp src/ship/BlackjackTable.cpp src/ship/Machines.cpp)
target_link_libraries(LoadedDeck PRIVATE LoadedDeckCore RedlineGame)
target_compile_definitions(LoadedDeck PRIVATE _CRT_SECURE_NO_WARNINGS)

# Dresses people headless and writes them out posed, for the wardrobe tools (tools/characters).
add_executable(WardrobeProbe EXCLUDE_FROM_ALL tools/characters/WardrobeProbe.cpp)
target_link_libraries(WardrobeProbe PRIVATE RedlineGame)
target_compile_definitions(WardrobeProbe PRIVATE _CRT_SECURE_NO_WARNINGS)

# Close-up pictures of the street people and animals, with no window (docs/STREET-LIFE.md).
add_executable(StreetProbe EXCLUDE_FROM_ALL tools/street/StreetProbe.cpp src/tokyo/Beasts.cpp src/tokyo/Cast.cpp src/tokyo/StreetProps.cpp)
target_link_libraries(StreetProbe PRIVATE LoadedDeckCore RedlineGame)
target_compile_definitions(StreetProbe PRIVATE _CRT_SECURE_NO_WARNINGS)

# Close-up pictures of hands holding umbrellas, trays and steering wheels, with no window (docs/ROOM.md).
add_executable(HoldProbe EXCLUDE_FROM_ALL tools/people/HoldProbe.cpp src/People.cpp src/ship/Gestures.cpp src/ship/Handwork.cpp src/tokyo/Garage.cpp)
target_link_libraries(HoldProbe PRIVATE LoadedDeckCore RedlineGame)
target_compile_definitions(HoldProbe PRIVATE _CRT_SECURE_NO_WARNINGS)

# The game's own files, copied beside it as assets/deck/...
file(GLOB_RECURSE _deck_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
foreach(_file IN LISTS _deck_files)
    file(RELATIVE_PATH _rel "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${_file}")
    configure_file("${_file}" "${CMAKE_BINARY_DIR}/bin/assets/deck/${_rel}" COPYONLY)
endforeach()

foreach(_target LoadedDeckCore LoadedDeck LoadedDeckChecks LoadedDeckSignChecks LoadedDeckSigns LoadedDeckTimetableChecks StreetProbe)
    if(MSVC)
        target_compile_options(${_target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${_target} PRIVATE -Wall -Wextra)
    endif()
endforeach()

# Headless: does the club's crowd keep its feet and its distance, and is the barman's book fair?
add_executable(LoadedDeckRoomChecks EXCLUDE_FROM_ALL tests/RoomChecks.cpp src/Hud.cpp src/People.cpp src/ship/Company.cpp src/ship/Floor.cpp src/ship/Regard.cpp
    src/ship/WaveBook.cpp src/ship/Gestures.cpp src/ship/Handwork.cpp src/ship/Hall.cpp src/ship/HallShell.cpp src/ship/Props.cpp)
target_link_libraries(LoadedDeckRoomChecks PRIVATE LoadedDeckCore RedlineGame)
target_compile_definitions(LoadedDeckRoomChecks PRIVATE _CRT_SECURE_NO_WARNINGS)

# Headless: does the engine read the landmarks (tools/blender/make_tokyo_landmarks.py) whole?
add_executable(LandmarkChecks EXCLUDE_FROM_ALL tests/LandmarkChecks.cpp)
target_link_libraries(LandmarkChecks PRIVATE Redline::Engine)

# The same for cho-han, oicho-kabu and stud.
add_executable(LoadedDeckHouseChecks tests/HouseChecks.cpp)
target_link_libraries(LoadedDeckHouseChecks PRIVATE LoadedDeckCore)
if(MSVC)
    target_compile_options(LoadedDeckHouseChecks PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(LoadedDeckHouseChecks PRIVATE -Wall -Wextra)
endif()

# Pachinko: is a machine worth what its nails say?
add_executable(LoadedDeckPachinkoChecks tests/PachinkoChecks.cpp)
target_link_libraries(LoadedDeckPachinkoChecks PRIVATE LoadedDeckCore)

# Pool on a rolling deck: the table's physics, the rules and the other man's thinking.
add_executable(LoadedDeckPoolChecks tests/PoolChecks.cpp src/ship/PoolSea.cpp src/ship/PoolMatch.cpp)
target_link_libraries(LoadedDeckPoolChecks PRIVATE LoadedDeckCore)
target_sources(LoadedDeck PRIVATE src/ship/Pool.h src/ship/PoolSea.cpp src/ship/PoolSea.h src/ship/PoolMatch.cpp src/ship/PoolMatch.h
    src/ship/PoolTable.cpp src/ship/PoolThings.cpp)
if(MSVC)
    target_compile_options(LoadedDeckPoolChecks PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(LoadedDeckPoolChecks PRIVATE -Wall -Wextra)
endif()

# The rooms ashore: cho-han under the railway, oicho-kabu over the lender's.
target_sources(LoadedDeck PRIVATE src/rooms/CardRoom.cpp src/rooms/DiceDen.cpp src/rooms/Kneel.cpp src/rooms/Kneel.h src/rooms/Parlour.cpp src/rooms/Parlour.h src/rooms/ParlourKit.cpp src/rooms/ParlourKit.h src/rooms/Room.h src/rooms/Rooms.cpp src/rooms/Rooms.h)

# The typhoon: wind among the buildings, what it moves, and the signs it brings down.
target_sources(LoadedDeckCore PRIVATE src/tokyo/WindField.cpp src/tokyo/AwningList.cpp src/tokyo/WindField.h src/tokyo/Aero.cpp src/tokyo/Aero.h src/tokyo/Brolly.cpp src/tokyo/Brolly.h)
add_executable(LoadedDeckWindChecks tests/WindChecks.cpp)
target_link_libraries(LoadedDeckWindChecks PRIVATE LoadedDeckCore)
if(MSVC)
    target_compile_options(LoadedDeckWindChecks PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(LoadedDeckWindChecks PRIVATE -Wall -Wextra)
endif()
target_sources(LoadedDeck PRIVATE src/tokyo/Gale.cpp src/tokyo/GaleBits.cpp src/tokyo/Gale.h src/tokyo/Tear.cpp src/tokyo/Tear.h src/tokyo/Knock.h src/tokyo/Awnings.cpp src/tokyo/Awnings.h src/tokyo/Cloth.h)
# The same on the real streets, with real bodies.
add_executable(LoadedDeckGaleChecks EXCLUDE_FROM_ALL tests/GaleChecks.cpp src/tokyo/Gale.cpp src/tokyo/GaleBits.cpp src/tokyo/Tear.cpp src/tokyo/Crowd.cpp src/tokyo/Garage.cpp src/tokyo/StreetProps.cpp
    src/People.cpp src/Sound.cpp)
target_link_libraries(LoadedDeckGaleChecks PRIVATE LoadedDeckCore RedlineGame)
target_compile_definitions(LoadedDeckGaleChecks PRIVATE _CRT_SECURE_NO_WARNINGS)

# What's lying about the streets tonight, and what the pawnbroker says to it.
add_executable(LoadedDeckLostChecks tests/LostChecks.cpp src/tokyo/Lost.cpp src/Hud.cpp)
target_link_libraries(LoadedDeckLostChecks PRIVATE LoadedDeckCore)

# People standing still stay where they're put, whichever captured stance they draw.
add_executable(LoadedDeckStanceChecks tests/StanceChecks.cpp)
target_include_directories(LoadedDeckStanceChecks PRIVATE src)
target_link_libraries(LoadedDeckStanceChecks PRIVATE LoadedDeckCore RedlineGame)

# The rivals and the Captain's table: their money and habits headless, the rest in the game.
add_executable(LoadedDeckRivalChecks tests/RivalChecks.cpp)
target_link_libraries(LoadedDeckRivalChecks PRIVATE LoadedDeckCore)
if(MSVC)
    target_compile_options(LoadedDeckRivalChecks PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(LoadedDeckRivalChecks PRIVATE -Wall -Wextra)
endif()
target_sources(LoadedDeck PRIVATE src/ship/Cabin.cpp src/ship/Cabin.h src/ship/Figures.cpp src/ship/Figures.h src/ship/Rivals.cpp src/ship/Rivals.h
    src/ship/StudTable.cpp)
