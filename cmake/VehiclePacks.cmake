# Fetches the handed-over vehicles (assets/vehicles.txt, assets/vehicle-lists/*.txt) into bin/assets/vehicles/<slug>/.
#
# vvslov's vehicles (the new line of cars, the supercars, the heavy trucks, and every
# vehicle after them) live in the private repository Redline-Vehicles, one zip per vehicle
# in its folder packs/ (its GAME-PACKS.md lists them). They are fetched with YOUR OWN GitHub sign-in through GitHub's
# command line tool, the same way as the furniture (cmake/FurniturePacks.cmake). Nothing
# secret is kept here. Once per computer:
#
#   winget install --id GitHub.cli
#   gh auth login
#
# then configure again. Without the tool, a sign-in or access, the game builds and runs
# just the same: each vehicle falls back to the car the repository has under its name
# (assets/cars/<slug>/), and the vehicles that are new altogether (the supercars) are left
# out of the catalogue.
#
# CI sets REDLINE_REQUIRE_VEHICLE_PACKS=1 (with GH_TOKEN from the repository secret
# REDLINE_PACKS_TOKEN) on Redline's own branches: there a missing pack stops the configure
# step, so the checks never run quietly on the old cars.
#
# assets/vehicles.txt and assets/vehicle-lists/<set>.txt have one pack a line: <file> <sha256> <bytes> [release:<tag>],
# the file named vehicle-<slug>-<first 8 of its sha256>.zip, so a rebuilt vehicle is a new file and older
# versions of the game still find theirs. Without a fourth word the zip is in Redline-Vehicles' packs/ folder
# (every pack up to 2027-01-02); with release:<tag> it is an asset of that release of Redline-Vehicles (a
# dated packs-YYMMDD release: from 2027-01-02 new packs go there, so the repository stops growing). Either
# way it is checked against its sha256. tools/vehicles/make_packs.py writes the zips and
# their lines; docs/wiki/Vehicles.md says how a vehicle goes in.
#
# Working on the packs themselves: -DREDLINE_VEHICLE_PACKS_DIR=<folder of <slug>/ folders>
# copies them in instead (no download).
option(REDLINE_DOWNLOAD_VEHICLES "Fetch the handed-over vehicles (needs a GitHub sign-in with access)" ON)
set(REDLINE_VEHICLES_REPO "fggngnd-dot/Redline-Vehicles" CACHE STRING "The private repository the vehicle packs are in")
set(REDLINE_VEHICLES_REF "main" CACHE STRING "The branch (or commit) of it whose packs/ folder holds the packs")
# (Until 12-24 the packs were on a work branch; a build folder made then still has it cached: new packs are only on main.)
if(REDLINE_VEHICLES_REF STREQUAL "claude/project-thread-rv331b")
    set(REDLINE_VEHICLES_REF "main" CACHE STRING "The branch (or commit) of it whose packs/ folder holds the packs" FORCE)
endif()
set(REDLINE_VEHICLE_PACKS_DIR "" CACHE PATH "A local folder of vehicle packs (<slug>/) to use instead of downloading them")

function(redline_vehicle_packs)
    set(_required "$ENV{REDLINE_REQUIRE_VEHICLE_PACKS}")
    if(_required STREQUAL "1")
        set(_level FATAL_ERROR)
    else()
        set(_level STATUS)
    endif()
    set(_dest "${REDLINE_ASSET_DIR}/vehicles")
    if(REDLINE_VEHICLE_PACKS_DIR)
        file(GLOB _dirs LIST_DIRECTORIES true "${REDLINE_VEHICLE_PACKS_DIR}/*")
        foreach(_dir IN LISTS _dirs)
            if(IS_DIRECTORY "${_dir}")
                get_filename_component(_slug "${_dir}" NAME)
                file(GLOB _files "${_dir}/*")
                foreach(_file IN LISTS _files)
                    get_filename_component(_name "${_file}" NAME)
                    configure_file("${_file}" "${_dest}/${_slug}/${_name}" COPYONLY)
                endforeach()
            endif()
        endforeach()
        message(STATUS "Redline: vehicle packs copied from ${REDLINE_VEHICLE_PACKS_DIR}")
        return()
    endif()
    # Every list: assets/vehicles.txt (the sets from before 12-25) and one small file a set after it in
    # assets/vehicle-lists/, so pull requests that bring in different sets never edit the same lines.
    set(_lists "")
    if(EXISTS "${CMAKE_SOURCE_DIR}/assets/vehicles.txt")
        list(APPEND _lists "${CMAKE_SOURCE_DIR}/assets/vehicles.txt")
    endif()
    file(GLOB _set_lists "${CMAKE_SOURCE_DIR}/assets/vehicle-lists/*.txt")
    list(SORT _set_lists)
    list(APPEND _lists ${_set_lists})
    if(NOT REDLINE_DOWNLOAD_VEHICLES OR NOT _lists)
        return()
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_lists})
    set(_stamps "${REDLINE_ASSET_DIR}/packs")
    set(_lines "")
    foreach(_list IN LISTS _lists)
        file(STRINGS "${_list}" _these REGEX "^[^#]")
        list(APPEND _lines ${_these})
    endforeach()
    set(_missing "")
    foreach(_line IN LISTS _lines)
        string(REPLACE " " ";" _f "${_line}")
        list(GET _f 0 _name)
        if(NOT EXISTS "${_stamps}/${_name}.ok")
            list(APPEND _missing "${_line}")
        endif()
    endforeach()
    list(LENGTH _missing _count)
    if(_count EQUAL 0)
        return()
    endif()

    set(_how "The game builds and runs without them, with the repository's own cars. To get them: install GitHub's tool "
             "(winget install --id GitHub.cli), sign in with an account that has access (gh auth login), configure again.")
    find_program(REDLINE_GH gh HINTS "$ENV{ProgramFiles}/GitHub CLI" DOC "GitHub's command line tool")
    if(NOT REDLINE_GH)
        message(${_level} "Redline: the handed-over vehicles are private and GitHub's command line tool isn't installed. ${_how}")
        return()
    endif()
    set(ENV{GH_PROMPT_DISABLED} 1) # never stop the build to ask something
    execute_process(COMMAND "${REDLINE_GH}" api "repos/${REDLINE_VEHICLES_REPO}/contents/GAME-PACKS.md?ref=${REDLINE_VEHICLES_REF}" --silent
                    RESULT_VARIABLE _no OUTPUT_QUIET ERROR_VARIABLE _why TIMEOUT 60)
    if(NOT _no EQUAL 0)
        message(${_level} "Redline: the handed-over vehicles are private and this computer isn't signed in to GitHub with access "
                          "to them (or is offline): ${_why} ${_how}")
        return()
    endif()

    message(STATUS "Redline: downloading ${_count} vehicle pack(s) (first time only)...")
    file(MAKE_DIRECTORY "${_stamps}")
    set(_failed "")
    foreach(_line IN LISTS _missing)
        string(REPLACE " " ";" _f "${_line}")
        list(GET _f 0 _name)
        list(GET _f 1 _sha)
        list(LENGTH _f _words)
        set(_tag "")
        if(_words GREATER 3)
            list(GET _f 3 _where)
            if(_where MATCHES "^release:(.+)$")
                set(_tag "${CMAKE_MATCH_1}")
            endif()
        endif()
        set(_zip "${_stamps}/${_name}")
        set(_why "")
        set(_url "repos/${REDLINE_VEHICLES_REPO}/contents/packs/${_name}?ref=${REDLINE_VEHICLES_REF}")
        set(_accept "Accept: application/vnd.github.raw")
        if(_tag)
            # A release asset: find its id in the release, then fetch its bytes.
            set(_accept "Accept: application/octet-stream")
            set(_url "")
            foreach(_try RANGE 1 3)
                execute_process(COMMAND "${REDLINE_GH}" api "repos/${REDLINE_VEHICLES_REPO}/releases/tags/${_tag}"
                                        --jq ".assets[] | select(.name == \"${_name}\") | .id"
                                OUTPUT_VARIABLE _asset RESULT_VARIABLE _bad ERROR_VARIABLE _why TIMEOUT 120)
                string(STRIP "${_asset}" _asset)
                if(_bad EQUAL 0 AND _asset MATCHES "^[0-9]+$")
                    set(_url "repos/${REDLINE_VEHICLES_REPO}/releases/assets/${_asset}")
                    break()
                endif()
            endforeach()
            if(NOT _url)
                set(_why "not found in release ${_tag} ${_why}")
            endif()
        endif()
        set(_got "")
        foreach(_try RANGE 1 3) # one dropped connection should not cost a pack
            if(NOT _url)
                break()
            endif()
            execute_process(COMMAND "${REDLINE_GH}" api -H "${_accept}" "${_url}"
                            OUTPUT_FILE "${_zip}" RESULT_VARIABLE _bad ERROR_VARIABLE _why TIMEOUT 1800)
            if(_bad EQUAL 0 AND EXISTS "${_zip}")
                file(SHA256 "${_zip}" _got)
            endif()
            if(_got STREQUAL _sha)
                break()
            endif()
        endforeach()
        if(_got STREQUAL _sha)
            # vehicle-<slug>-<sha8>.zip holds vehicles/<slug>/: an older version's files go first.
            string(REGEX REPLACE "^vehicle-(.*)-[0-9a-f]+\\.zip$" "\\1" _slug "${_name}")
            file(REMOVE_RECURSE "${_dest}/${_slug}")
            file(ARCHIVE_EXTRACT INPUT "${_zip}" DESTINATION "${REDLINE_ASSET_DIR}")
            file(WRITE "${_zip}.ok" "Unpacked into bin/assets/vehicles. Delete this file and configure again to fetch the pack again.\n")
        else()
            list(APPEND _failed "${_name}")
            message(WARNING "Redline: could not download ${_name} (${_why})")
        endif()
        file(REMOVE "${_zip}")
    endforeach()
    if(NOT _failed)
        message(STATUS "Redline: all handed-over vehicles downloaded")
    else()
        list(LENGTH _failed _n)
        message(${_level} "Redline: ${_n} vehicle pack(s) missing (${_failed}): those vehicles fall back to the repository's cars. "
                          "Configure again to retry.")
    endif()
endfunction()
redline_vehicle_packs()
