# Motion capture clips (assets/motion/*.rmc, made by tools/mocap/retarget.py
# from the CMU Graphics Lab Motion Capture Database) are small and kept in
# the repository: copy them next to the game on every configure, and
# configure again when one changes.
file(GLOB REDLINE_MOTION_CLIPS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/motion/*.rmc")
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin/assets/motion")
foreach(_clip IN LISTS REDLINE_MOTION_CLIPS)
    get_filename_component(_name "${_clip}" NAME)
    configure_file("${_clip}" "${CMAKE_BINARY_DIR}/bin/assets/motion/${_name}" COPYONLY)
endforeach()
