# Fetches the hand-built furniture (assets/furniture.txt) into bin/assets.
#
# The models are not public: they are release files of a private GitHub
# repository, fetched with YOUR OWN GitHub sign-in through GitHub's command
# line tool. Nothing secret is kept here. Once per computer:
#
#   winget install --id GitHub.cli
#   gh auth login
#
# then configure again. Without the tool, a sign-in or access, the game builds
# and runs just the same, furnished with its built-in pieces.
#
# assets/furniture.txt has one pack a line: <file> <sha256> <bytes>. A file's
# name carries the start of its checksum, so a changed pack is a new file and
# older versions of the game still find theirs. tools/furniture/make_batch.py
# writes the packs and their lines.
option(REDLINE_DOWNLOAD_FURNITURE "Fetch the hand-built furniture (needs a GitHub sign-in with access)" ON)
set(REDLINE_FURNITURE_REPO "fggngnd-dot/Redline-Furniture" CACHE STRING "The private repository the furniture packs are in")
set(REDLINE_FURNITURE_RELEASE "packs" CACHE STRING "The release in it that holds the packs")

function(redline_furniture_packs)
    set(_list "${CMAKE_SOURCE_DIR}/assets/furniture.txt")
    if(NOT REDLINE_DOWNLOAD_FURNITURE OR NOT EXISTS "${_list}")
        return()
    endif()
    # A stamp for each pack that is already unpacked.
    set(_stamps "${REDLINE_ASSET_DIR}/packs")
    file(STRINGS "${_list}" _lines REGEX "^[^#]")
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

    find_program(REDLINE_GH gh HINTS "$ENV{ProgramFiles}/GitHub CLI" DOC "GitHub's command line tool")
    set(_how "The game builds and runs without it, with its built-in furniture. To get it: install GitHub's tool "
             "(winget install --id GitHub.cli), sign in with an account that has access (gh auth login), configure again.")
    string(CONCAT _how ${_how})
    if(NOT REDLINE_GH)
        message(STATUS "Redline: the hand-built furniture is private and GitHub's command line tool isn't installed. ${_how}")
        return()
    endif()
    set(ENV{GH_PROMPT_DISABLED} 1) # never stop the build to ask something
    execute_process(COMMAND "${REDLINE_GH}" release view "${REDLINE_FURNITURE_RELEASE}" --repo "${REDLINE_FURNITURE_REPO}" --json tagName
                    RESULT_VARIABLE _no OUTPUT_QUIET ERROR_QUIET TIMEOUT 60)
    if(NOT _no EQUAL 0)
        message(STATUS "Redline: the hand-built furniture is private and this computer isn't signed in to GitHub with access to it "
                       "(or is offline). ${_how}")
        return()
    endif()

    message(STATUS "Redline: downloading ${_count} furniture pack(s) (first time only)...")
    file(MAKE_DIRECTORY "${_stamps}")
    set(_failed 0)
    foreach(_line IN LISTS _missing)
        string(REPLACE " " ";" _f "${_line}")
        list(GET _f 0 _name)
        list(GET _f 1 _sha)
        set(_zip "${_stamps}/${_name}")
        foreach(_try RANGE 1 3) # one dropped connection should not cost a pack
            execute_process(COMMAND "${REDLINE_GH}" release download "${REDLINE_FURNITURE_RELEASE}" --repo "${REDLINE_FURNITURE_REPO}"
                                    --pattern "${_name}" --dir "${_stamps}" --clobber
                            RESULT_VARIABLE _bad OUTPUT_QUIET ERROR_VARIABLE _why TIMEOUT 1800)
            set(_got "")
            if(_bad EQUAL 0 AND EXISTS "${_zip}")
                file(SHA256 "${_zip}" _got)
            endif()
            if(_got STREQUAL _sha)
                break()
            endif()
        endforeach()
        if(_got STREQUAL _sha)
            file(ARCHIVE_EXTRACT INPUT "${_zip}" DESTINATION "${REDLINE_ASSET_DIR}")
            file(WRITE "${_zip}.ok" "Unpacked into bin/assets. Delete this file and configure again to fetch the pack again.\n")
        else()
            math(EXPR _failed "${_failed} + 1")
            message(WARNING "Redline: could not download ${_name} (${_why})")
        endif()
        file(REMOVE "${_zip}")
    endforeach()
    if(_failed EQUAL 0)
        message(STATUS "Redline: all hand-built furniture downloaded")
    else()
        message(WARNING "Redline: ${_failed} furniture pack(s) missing: those pieces are left out. Configure again to retry.")
    endif()
endfunction()
redline_furniture_packs()
