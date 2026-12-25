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

# Recorded lines (assets/voice/**.flac) and the mouth that goes with each (.mouth, tools/voice/mouths.py).
file(GLOB_RECURSE REDLINE_VOICE CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/assets/voice/*.flac" "${CMAKE_SOURCE_DIR}/assets/voice/*.mouth")
foreach(_take ${REDLINE_VOICE})
    file(RELATIVE_PATH _rel "${CMAKE_SOURCE_DIR}/assets/voice" "${_take}")
    configure_file("${_take}" "${CMAKE_BINARY_DIR}/bin/assets/voice/${_rel}" COPYONLY)
endforeach()
