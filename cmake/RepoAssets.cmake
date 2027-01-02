# Assets made for Redline and kept in the repository, copied next to the
# game beside the downloaded ones (no Blender needed to build):
#   assets/textures/...         e.g. the weathering masks (tools/blender/bake_grime.py)
#   assets/props/street-names.png the street name signs' names, in the props project's sign lettering
#                               (tools/props/print_street_names.py)
#   assets/models/redline_props street props modelled and baked in Blender
#                               (tools/blender/make_street_props.py)
#   assets/models/redline_interior the interiors' fixture kit, one atlas
#                               (tools/blender/make_interior_kit.py)
#   assets/models/valuables     gems (tools/gems/convert_gems.py, from vvslov's GemProject) and the
#                               valuables kit + catalogue (tools/blender/make_valuables_kit.py)
#   assets/models/gear          Teo's equipment (tools/blender/make_gear_kit.py)
#   assets/models/sentinel      Sentinel Tower's museum letters (tools/blender/make_sentinel_letters.py)
#   assets/textures/sentinel    the museum's prints: the game's own renders (tools/sentinel/make_museum_prints.py)
#   assets/animals              sculpted animal bodies (tools/wildlife/build_animal.py)
#   assets/collapses            hero collapses baked by RedlineBakeHeroes (tools/bake/BakeHeroes.cpp)
#   assets/characters/<name>/   character packs: shape + baked skin maps
#                               (tools/characters/build_character.py)
#   assets/furniture-stock      where the generated rooms may use each hand-built piece (tools/furniture/batches/rooms.txt;
#                               the pieces themselves come in the private packs: cmake/FurniturePacks.cmake)
#   assets/newspaper           photographs for the Courier: the game's own renders (timetravel/Newspaper.h)
#   assets/cars/<model>/        car packs: Blender-built bodies, glass and LODs
#   assets/walk-in/<slug>.walk  what the inside of a vehicle you walk in offers (tools/cars/walkin.py)
#                               (tools/cars/build_car.py)
file(GLOB_RECURSE REDLINE_REPO_ASSETS CONFIGURE_DEPENDS
     "${CMAKE_SOURCE_DIR}/assets/textures/*.png"
     "${CMAKE_SOURCE_DIR}/assets/furniture-stock/*.txt"
     "${CMAKE_SOURCE_DIR}/assets/props/*.png"
     "${CMAKE_SOURCE_DIR}/assets/textures/sentinel/*.jpg"
     "${CMAKE_SOURCE_DIR}/assets/models/redline_props/*.gltf"
     "${CMAKE_SOURCE_DIR}/assets/models/redline_props/*.bin"
     "${CMAKE_SOURCE_DIR}/assets/models/redline_props/*.png"
     "${CMAKE_SOURCE_DIR}/assets/models/redline_interior/*.gltf"
     "${CMAKE_SOURCE_DIR}/assets/models/redline_interior/*.bin"
     "${CMAKE_SOURCE_DIR}/assets/models/redline_interior/*.png"
     "${CMAKE_SOURCE_DIR}/assets/models/valuables/*.gltf"
     "${CMAKE_SOURCE_DIR}/assets/models/valuables/*.bin"
     "${CMAKE_SOURCE_DIR}/assets/models/valuables/*.png"
     "${CMAKE_SOURCE_DIR}/assets/models/valuables/*.txt"
     "${CMAKE_SOURCE_DIR}/assets/models/gear/*.gltf"
     "${CMAKE_SOURCE_DIR}/assets/models/gear/*.bin"
     "${CMAKE_SOURCE_DIR}/assets/models/sentinel/*.gltf"
     "${CMAKE_SOURCE_DIR}/assets/models/sentinel/*.bin"
     "${CMAKE_SOURCE_DIR}/assets/collapses/*.hero"
     "${CMAKE_SOURCE_DIR}/assets/animals/*.apack"
     "${CMAKE_SOURCE_DIR}/assets/characters/*.char"
     "${CMAKE_SOURCE_DIR}/assets/characters/*.target"
     "${CMAKE_SOURCE_DIR}/assets/characters/*.faceuv"
     "${CMAKE_SOURCE_DIR}/assets/characters/*.garment"
     "${CMAKE_SOURCE_DIR}/assets/characters/*.body"
     "${CMAKE_SOURCE_DIR}/assets/characters/*.expr"
     "${CMAKE_SOURCE_DIR}/assets/characters/*.hair"
     "${CMAKE_SOURCE_DIR}/assets/characters/*.jpg"
     "${CMAKE_SOURCE_DIR}/assets/characters/*.txt"
     "${CMAKE_SOURCE_DIR}/assets/newspaper/*.jpg"
     "${CMAKE_SOURCE_DIR}/assets/cars/*.carpack"
     "${CMAKE_SOURCE_DIR}/assets/cars/*.parts"
     "${CMAKE_SOURCE_DIR}/assets/cars/*.json"
     "${CMAKE_SOURCE_DIR}/assets/walk-in/*.walk"
     "${CMAKE_SOURCE_DIR}/assets/maps/*.txt"
     "${CMAKE_SOURCE_DIR}/assets/maps/*.heights")
foreach(_file ${REDLINE_REPO_ASSETS})
    file(RELATIVE_PATH _rel "${CMAKE_SOURCE_DIR}/assets" "${_file}")
    configure_file("${_file}" "${CMAKE_BINARY_DIR}/bin/assets/${_rel}" COPYONLY)
endforeach()
