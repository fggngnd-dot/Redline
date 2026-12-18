# The missions (assets/missions/*.mission, plain text: see
# game/src/story/MissionScript.h), copied next to the game so they're read at
# run time: change one and reload it from the dev menu, no rebuild needed.
file(GLOB REDLINE_MISSION_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/missions/*.mission")
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin/assets/missions")
foreach(_mission ${REDLINE_MISSION_FILES})
    get_filename_component(_name "${_mission}" NAME)
    configure_file("${_mission}" "${CMAKE_BINARY_DIR}/bin/assets/missions/${_name}" COPYONLY)
endforeach()
