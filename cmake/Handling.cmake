# The handling file (assets/handling/handling.txt: every car's engine, gears,
# brakes, springs, grip and tyre curves; see game/src/vehicles/Handling.h),
# copied next to the game. A build of a local clone reads the repository's
# copy instead, live: save it while the game runs and the cars change.
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin/assets/handling")
if(EXISTS "${CMAKE_SOURCE_DIR}/assets/handling/handling.txt")
    configure_file("${CMAKE_SOURCE_DIR}/assets/handling/handling.txt" "${CMAKE_BINARY_DIR}/bin/assets/handling/handling.txt" COPYONLY)
endif()
