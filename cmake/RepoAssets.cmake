# Assets made for Redline and kept in the repository, copied next to the
# game beside the downloaded ones (no Blender needed to build):
#   assets/textures/...         e.g. the weathering masks (tools/blender/bake_grime.py)
#   assets/models/redline_props street props modelled and baked in Blender
#                               (tools/blender/make_street_props.py)
#   assets/collapses            hero collapses baked by RedlineBakeHeroes (tools/bake/BakeHeroes.cpp)
file(GLOB_RECURSE REDLINE_REPO_ASSETS CONFIGURE_DEPENDS
     "${CMAKE_SOURCE_DIR}/assets/textures/*.png"
     "${CMAKE_SOURCE_DIR}/assets/models/redline_props/*.gltf"
     "${CMAKE_SOURCE_DIR}/assets/models/redline_props/*.bin"
     "${CMAKE_SOURCE_DIR}/assets/models/redline_props/*.png"
     "${CMAKE_SOURCE_DIR}/assets/collapses/*.hero")
foreach(_file ${REDLINE_REPO_ASSETS})
    file(RELATIVE_PATH _rel "${CMAKE_SOURCE_DIR}/assets" "${_file}")
    configure_file("${_file}" "${CMAKE_BINARY_DIR}/bin/assets/${_rel}" COPYONLY)
endforeach()
