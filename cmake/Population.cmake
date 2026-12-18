# The population table (assets/population/population.txt: who is out on the
# street by kind of district and hour; see game/src/Population.h), copied
# next to the game. A build of a local clone reads the repository's copy
# instead, live: save it while the game runs and the streets change.
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin/assets/population")
if(EXISTS "${CMAKE_SOURCE_DIR}/assets/population/population.txt")
    configure_file("${CMAKE_SOURCE_DIR}/assets/population/population.txt" "${CMAKE_BINARY_DIR}/bin/assets/population/population.txt" COPYONLY)
endif()
