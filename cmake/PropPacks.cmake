# Fetches the street props (lamps, hydrants, bins, benches, meters... assets/props/street-pieces.txt)
# into bin/assets/street-props/.
#
# They are vvslov's own Blender models, made in a props project of theirs and kept in the private
# repository Redline-Environment-Props (folder street-props/). assets/props/street-props.tsv lists
# every file this version of the game uses (its .gltf, .bin, images, .parts.txt), each with its size
# and SHA-256, and on its first line the commit they come from. They are fetched with YOUR OWN GitHub
# sign-in through GitHub's command line tool, like the vehicles (cmake/VehiclePacks.cmake). Once per
# computer:
#
#   winget install --id GitHub.cli
#   gh auth login
#
# then configure again. Without the tool, a sign-in or access, the game builds and runs just the same
# with the street props it had before (assets/models/...). A file already fetched with the right
# SHA-256 is never fetched again (about 530 MB the first time).
#
# CI sets REDLINE_REQUIRE_PROP_PACKS=1 only where it knows its token can read the repository.
#
# Working on the props themselves: -DREDLINE_PROP_PACKS_DIR=<a clone of Redline-Environment-Props>
# copies the listed files from it instead (no download).
option(REDLINE_DOWNLOAD_PROPS "Fetch the street props (needs a GitHub sign-in with access)" ON)
set(REDLINE_PROPS_REPO "fggngnd-dot/Redline-Environment-Props" CACHE STRING "The private repository the street props are in")
set(REDLINE_PROP_PACKS_DIR "" CACHE PATH "A clone of Redline-Environment-Props to copy the street props from instead of downloading them")

function(redline_prop_packs)
    set(_manifest "${CMAKE_SOURCE_DIR}/assets/props/street-props.tsv")
    if(NOT EXISTS "${_manifest}")
        return()
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_manifest}")
    set(_required "$ENV{REDLINE_REQUIRE_PROP_PACKS}")
    if(_required STREQUAL "1")
        set(_level FATAL_ERROR)
    else()
        set(_level STATUS)
    endif()
    set(_dest "${REDLINE_ASSET_DIR}/street-props")
    file(STRINGS "${_manifest}" _head LIMIT_COUNT 1)
    string(REGEX REPLACE "^# commit ([0-9a-f]+).*$" "\\1" _ref "${_head}")
    file(SHA256 "${_manifest}" _listSha)
    set(_stamp "${REDLINE_ASSET_DIR}/packs/street-props-${_listSha}.ok")
    if(EXISTS "${_stamp}" AND NOT REDLINE_PROP_PACKS_DIR)
        return()
    endif()
    file(STRINGS "${_manifest}" _lines REGEX "^[^#]")
    set(_todo "")
    foreach(_line IN LISTS _lines)
        string(REPLACE "\t" ";" _f "${_line}")
        list(GET _f 0 _rel)
        list(GET _f 2 _sha)
        set(_got "")
        if(EXISTS "${_dest}/${_rel}")
            file(SHA256 "${_dest}/${_rel}" _got)
        endif()
        if(NOT _got STREQUAL _sha)
            list(APPEND _todo "${_rel};${_sha}")
        endif()
    endforeach()
    list(LENGTH _todo _count)
    math(EXPR _count "${_count} / 2")

    if(REDLINE_PROP_PACKS_DIR)
        set(_failed 0)
        while(_todo)
            list(POP_FRONT _todo _rel _sha)
            set(_from "${REDLINE_PROP_PACKS_DIR}/street-props/${_rel}")
            set(_got "")
            if(EXISTS "${_from}")
                file(SHA256 "${_from}" _got)
            endif()
            if(_got STREQUAL _sha)
                configure_file("${_from}" "${_dest}/${_rel}" COPYONLY)
            else()
                math(EXPR _failed "${_failed} + 1")
                message(WARNING "Redline: ${_from} is missing or not the version assets/props/street-props.tsv names")
            endif()
        endwhile()
        message(STATUS "Redline: street props copied from ${REDLINE_PROP_PACKS_DIR} (${_count} file(s), ${_failed} missing)")
        return()
    endif()
    if(_count EQUAL 0)
        file(MAKE_DIRECTORY "${REDLINE_ASSET_DIR}/packs")
        file(WRITE "${_stamp}" "Street props are in bin/assets/street-props. Delete this file and configure again to check them.\n")
        return()
    endif()
    if(NOT REDLINE_DOWNLOAD_PROPS)
        return()
    endif()

    set(_how "The game builds and runs without them, with the older street props. To get them: install GitHub's tool "
             "(winget install --id GitHub.cli), sign in with an account that has access (gh auth login), configure again.")
    find_program(REDLINE_GH gh HINTS "$ENV{ProgramFiles}/GitHub CLI" DOC "GitHub's command line tool")
    if(NOT REDLINE_GH)
        message(${_level} "Redline: the street props are private and GitHub's command line tool isn't installed. ${_how}")
        return()
    endif()
    set(ENV{GH_PROMPT_DISABLED} 1) # never stop the build to ask something
    execute_process(COMMAND "${REDLINE_GH}" api "repos/${REDLINE_PROPS_REPO}/contents/README.md?ref=${_ref}" --silent
                    RESULT_VARIABLE _no OUTPUT_QUIET ERROR_VARIABLE _why TIMEOUT 60)
    if(NOT _no EQUAL 0)
        message(${_level} "Redline: the street props are private and this computer isn't signed in to GitHub with access "
                          "to them (or is offline): ${_why} ${_how}")
        return()
    endif()
    message(STATUS "Redline: downloading ${_count} street prop file(s) (about 530 MB the first time)...")
    set(_failed 0)
    while(_todo)
        list(POP_FRONT _todo _rel _sha)
        get_filename_component(_dir "${_dest}/${_rel}" DIRECTORY)
        file(MAKE_DIRECTORY "${_dir}")
        set(_part "${_dest}/${_rel}.part")
        foreach(_try RANGE 1 3) # one dropped connection should not cost a file
            execute_process(COMMAND "${REDLINE_GH}" api -H "Accept: application/vnd.github.raw"
                                    "repos/${REDLINE_PROPS_REPO}/contents/street-props/${_rel}?ref=${_ref}"
                            OUTPUT_FILE "${_part}" RESULT_VARIABLE _bad ERROR_VARIABLE _why TIMEOUT 600)
            set(_got "")
            if(_bad EQUAL 0 AND EXISTS "${_part}")
                file(SHA256 "${_part}" _got)
            endif()
            if(_got STREQUAL _sha)
                break()
            endif()
        endforeach()
        if(_got STREQUAL _sha)
            file(RENAME "${_part}" "${_dest}/${_rel}")
        else()
            file(REMOVE "${_part}")
            math(EXPR _failed "${_failed} + 1")
            message(WARNING "Redline: could not download street-props/${_rel} (${_why})")
        endif()
    endwhile()
    if(_failed EQUAL 0)
        file(MAKE_DIRECTORY "${REDLINE_ASSET_DIR}/packs")
        file(WRITE "${_stamp}" "Street props are in bin/assets/street-props. Delete this file and configure again to check them.\n")
        message(STATUS "Redline: all street props downloaded")
    else()
        message(${_level} "Redline: ${_failed} street prop file(s) missing: configure again to retry. Until then those props "
                          "use the older models.")
    endif()
endfunction()
redline_prop_packs()
