# Fetches the street people (the sculpted passers-by, assets/characters/crowd.txt) into
# bin/assets/characters/<name>/.
#
# Their packs (about 1 GB: a .char, a .body and maps for each of 40 people, plus the shared
# kit-men/ and kit-women/ maps) live in the private repository Redline-Characters, folder
# packs/, with MANIFEST.tsv listing every file, its size and its SHA-256. They are fetched
# with YOUR OWN GitHub sign-in through GitHub's command line tool, like the vehicles
# (cmake/VehiclePacks.cmake). Once per computer:
#
#   winget install --id GitHub.cli
#   gh auth login
#
# then configure again. Without the tool, a sign-in or access, the game builds and runs just
# the same with the older crowd (crowd.txt names packs that aren't there, so those looks stay
# as they were).
#
# REDLINE_CHARACTERS_REF (below) pins the commit of Redline-Characters this version of the game
# was checked with: a newer one goes in with the game code it needs. A file already fetched with
# the right SHA-256 is never fetched again.
#
# Working on the packs themselves: -DREDLINE_CHARACTER_PACKS_DIR=<folder of <name>/ folders>
# (a clone's packs/) copies them in instead (no download).
option(REDLINE_DOWNLOAD_CHARACTERS "Fetch the street people (needs a GitHub sign-in with access)" ON)
set(REDLINE_CHARACTERS_REPO "fggngnd-dot/Redline-Characters" CACHE STRING "The private repository the street people's packs are in")
# The commit of Redline-Characters whose packs/ this game was checked with. A newer version of the
# people is this one line (not a cache setting, so every build folder follows it); to try another
# commit without changing it: -DREDLINE_CHARACTERS_REF_OVERRIDE=<commit>.
set(REDLINE_CHARACTERS_REF "f31b17684547f51ed9829d626f9403a96a825421")
set(REDLINE_CHARACTERS_REF_OVERRIDE "" CACHE STRING "Fetch the street people from this commit of Redline-Characters instead")
if(REDLINE_CHARACTERS_REF_OVERRIDE)
    set(REDLINE_CHARACTERS_REF "${REDLINE_CHARACTERS_REF_OVERRIDE}")
endif()
set(REDLINE_CHARACTER_PACKS_DIR "" CACHE PATH "A local folder of character packs (<name>/) to use instead of downloading them")

function(redline_character_packs)
    set(_dest "${REDLINE_ASSET_DIR}/characters")
    if(REDLINE_CHARACTER_PACKS_DIR)
        file(GLOB _dirs LIST_DIRECTORIES true "${REDLINE_CHARACTER_PACKS_DIR}/*")
        foreach(_dir IN LISTS _dirs)
            if(IS_DIRECTORY "${_dir}")
                get_filename_component(_name "${_dir}" NAME)
                file(GLOB _files "${_dir}/*")
                foreach(_file IN LISTS _files)
                    get_filename_component(_leaf "${_file}" NAME)
                    configure_file("${_file}" "${_dest}/${_name}/${_leaf}" COPYONLY)
                endforeach()
            endif()
        endforeach()
        message(STATUS "Redline: street people copied from ${REDLINE_CHARACTER_PACKS_DIR}")
        return()
    endif()
    if(NOT REDLINE_DOWNLOAD_CHARACTERS)
        return()
    endif()
    set(_stamp "${REDLINE_ASSET_DIR}/packs/characters-${REDLINE_CHARACTERS_REF}.ok")
    if(EXISTS "${_stamp}")
        return()
    endif()
    set(_how "The game builds and runs without them, with the older crowd. To get them: install GitHub's tool "
             "(winget install --id GitHub.cli), sign in with an account that has access (gh auth login), configure again.")
    find_program(REDLINE_GH gh HINTS "$ENV{ProgramFiles}/GitHub CLI" DOC "GitHub's command line tool")
    if(NOT REDLINE_GH)
        message(STATUS "Redline: the street people are private and GitHub's command line tool isn't installed. ${_how}")
        return()
    endif()
    set(ENV{GH_PROMPT_DISABLED} 1)
    set(_manifest "${CMAKE_BINARY_DIR}/characters-MANIFEST.tsv")
    execute_process(COMMAND "${REDLINE_GH}" api -H "Accept: application/vnd.github.raw"
                            "repos/${REDLINE_CHARACTERS_REPO}/contents/MANIFEST.tsv?ref=${REDLINE_CHARACTERS_REF}"
                    OUTPUT_FILE "${_manifest}" RESULT_VARIABLE _no ERROR_VARIABLE _why TIMEOUT 60)
    if(NOT _no EQUAL 0)
        message(STATUS "Redline: the street people are private and this computer isn't signed in to GitHub with access "
                       "to them (or is offline): ${_why} ${_how}")
        return()
    endif()
    file(STRINGS "${_manifest}" _lines REGEX "^packs/")
    set(_todo "")
    foreach(_line IN LISTS _lines)
        string(REPLACE "\t" ";" _f "${_line}")
        list(GET _f 0 _path)
        list(GET _f 2 _sha)
        string(REGEX REPLACE "^packs/" "" _rel "${_path}")
        set(_got "")
        if(EXISTS "${_dest}/${_rel}")
            file(SHA256 "${_dest}/${_rel}" _got)
        endif()
        if(NOT _got STREQUAL _sha)
            list(APPEND _todo "${_path};${_sha}")
        endif()
    endforeach()
    list(LENGTH _todo _count)
    math(EXPR _count "${_count} / 2")
    if(_count GREATER 0)
        message(STATUS "Redline: downloading ${_count} street people file(s) (about 1 GB the first time)...")
    endif()
    set(_failed 0)
    while(_todo)
        list(POP_FRONT _todo _path _sha)
        string(REGEX REPLACE "^packs/" "" _rel "${_path}")
        get_filename_component(_dir "${_dest}/${_rel}" DIRECTORY)
        file(MAKE_DIRECTORY "${_dir}")
        set(_part "${_dest}/${_rel}.part")
        foreach(_try RANGE 1 3)
            execute_process(COMMAND "${REDLINE_GH}" api -H "Accept: application/vnd.github.raw"
                                    "repos/${REDLINE_CHARACTERS_REPO}/contents/${_path}?ref=${REDLINE_CHARACTERS_REF}"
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
            message(WARNING "Redline: could not download ${_path} (${_why})")
        endif()
    endwhile()
    if(_failed EQUAL 0)
        file(MAKE_DIRECTORY "${REDLINE_ASSET_DIR}/packs")
        file(WRITE "${_stamp}" "Street people at ${REDLINE_CHARACTERS_REF} are in bin/assets/characters. Delete this file and configure again to check them.\n")
        message(STATUS "Redline: all street people downloaded")
    else()
        message(STATUS "Redline: ${_failed} street people file(s) missing: configure again to retry. Until then those people may look wrong.")
    endif()
endfunction()
redline_character_packs()
