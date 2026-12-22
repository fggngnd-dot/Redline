# Recorded sounds (assets/sounds/**.flac, cut from real recordings by
# tools/sounds/build_sounds.py; credits in assets/sounds/CREDITS.md) are kept
# in the repository (about 11 MB): copy them next to the game on every
# configure, and configure again when one changes. Radio station songs
# (assets/sounds/stations/**.mp3, rendered by tools/music) come along too.
file(GLOB_RECURSE REDLINE_SOUND_FILES CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/assets/sounds/*.flac" "${CMAKE_SOURCE_DIR}/assets/sounds/*.mp3"
    "${CMAKE_SOURCE_DIR}/assets/sounds/*.txt" "${CMAKE_SOURCE_DIR}/assets/sounds/*.hrtf")
foreach(_sound IN LISTS REDLINE_SOUND_FILES)
    file(RELATIVE_PATH _rel "${CMAKE_SOURCE_DIR}/assets/sounds" "${_sound}")
    configure_file("${_sound}" "${CMAKE_BINARY_DIR}/bin/assets/sounds/${_rel}" COPYONLY)
endforeach()
