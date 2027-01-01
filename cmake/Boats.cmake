# Boat packs (assets/boats/<slug>/<slug>.boatpack, built in Blender by
# tools/boats/build_boat.py) are kept in the repository so a fresh clone builds
# without Blender: copy them next to the game on every configure, and configure
# again when one changes.
file(GLOB_RECURSE REDLINE_BOAT_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/boats/*.boatpack")
foreach(_boat IN LISTS REDLINE_BOAT_FILES)
    file(RELATIVE_PATH _rel "${CMAKE_SOURCE_DIR}/assets/boats" "${_boat}")
    configure_file("${_boat}" "${CMAKE_BINARY_DIR}/bin/assets/boats/${_rel}" COPYONLY)
endforeach()
