# Downloads the game's textures and models (all CC0, free to use) the first
# time you configure, into bin/assets next to the game. About 175 MB, once:
# later configures only check that every file is there. Listed in
# assets/assets.txt (with SHA-256 sums, so a file can never be swapped);
# credits in assets/CREDITS.md.
#
# A line whose file ends in .zip is a pack (the hand-built furniture): it is
# unpacked into bin/assets and a note is left where the zip was.
#
# No internet? The game still builds and runs, with plain stand-in surfaces
# and the old placeholder character. Configure again later to fetch them.
option(REDLINE_DOWNLOAD_ASSETS "Download the free (CC0) textures and models the game uses" ON)
set(REDLINE_ASSET_DIR "${CMAKE_BINARY_DIR}/bin/assets")

if(REDLINE_DOWNLOAD_ASSETS)
    file(STRINGS "${CMAKE_SOURCE_DIR}/assets/assets.txt" _asset_lines REGEX "^[^#]")
    set(_missing "")
    foreach(_line IN LISTS _asset_lines)
        string(REPLACE " " ";" _f "${_line}")
        list(GET _f 0 _dest)
        list(GET _f 1 _sha)
        set(_path "${REDLINE_ASSET_DIR}/${_dest}")
        # A stamp next to each file remembers it was checked, so configuring
        # again doesn't re-hash 175 MB every time.
        if(EXISTS "${_path}" AND EXISTS "${_path}.ok")
            file(READ "${_path}.ok" _stamp)
            if(_stamp STREQUAL _sha)
                continue()
            endif()
        endif()
        list(APPEND _missing "${_line}")
    endforeach()

    list(LENGTH _missing _count)
    if(_count GREATER 0)
        message(STATUS "Redline: downloading ${_count} asset file(s) into ${REDLINE_ASSET_DIR} (first time only)...")
        set(_failed 0)
        set(_done 0)
        foreach(_line IN LISTS _missing)
            string(REPLACE " " ";" _f "${_line}")
            list(GET _f 0 _dest)
            list(GET _f 1 _sha)
            list(GET _f 3 _url)
            set(_path "${REDLINE_ASSET_DIR}/${_dest}")
            if(EXISTS "${_path}")
                file(SHA256 "${_path}" _have)
                if(_have STREQUAL _sha)
                    file(WRITE "${_path}.ok" "${_sha}")
                    continue()
                endif()
            endif()
            # No EXPECTED_HASH here: with it, a failed download (a 404, a
            # dropped connection) is a CMake *error* that stops the whole
            # configure. Check the sum ourselves instead, and try twice.
            foreach(_try RANGE 1)
                file(DOWNLOAD "${_url}" "${_path}.part" STATUS _status TLS_VERIFY ON INACTIVITY_TIMEOUT 60)
                list(GET _status 0 _code)
                if(_code EQUAL 0)
                    file(SHA256 "${_path}.part" _got)
                    if(NOT _got STREQUAL _sha)
                        set(_code 1)
                        set(_status "1;checksum mismatch")
                    endif()
                endif()
                if(_code EQUAL 0)
                    break()
                endif()
            endforeach()
            if(_code EQUAL 0)
                if(_dest MATCHES "\\.zip$")
                    file(ARCHIVE_EXTRACT INPUT "${_path}.part" DESTINATION "${REDLINE_ASSET_DIR}")
                    file(REMOVE "${_path}.part")
                    file(WRITE "${_path}" "Unpacked into bin/assets. Delete this file to fetch the pack again.\n")
                else()
                    file(RENAME "${_path}.part" "${_path}")
                endif()
                file(WRITE "${_path}.ok" "${_sha}")
                math(EXPR _done "${_done} + 1")
                math(EXPR _tenth "${_done} % 20")
                if(_tenth EQUAL 0)
                    message(STATUS "Redline: ${_done} / ${_count} asset files")
                endif()
            else()
                file(REMOVE "${_path}.part")
                math(EXPR _failed "${_failed} + 1")
                list(GET _status 1 _why)
                message(WARNING "Redline: could not download ${_dest} (${_why})")
            endif()
        endforeach()
        if(_failed GREATER 0)
            message(WARNING "Redline: ${_failed} asset file(s) missing. The game runs with plain stand-ins; "
                            "configure again (Project > Configure Cache in Visual Studio) to retry.")
        else()
            message(STATUS "Redline: all assets downloaded")
        endif()
    endif()
    file(COPY "${CMAKE_SOURCE_DIR}/assets/CREDITS.md" DESTINATION "${REDLINE_ASSET_DIR}")
endif()
