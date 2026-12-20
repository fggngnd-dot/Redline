# NVIDIA Streamline (DLSS Super Resolution, and later Frame Generation +
# Reflex), pinned to the v2.14.16 release on NVIDIA's own GitHub and fetched
# the first time you configure on Windows: a 276 MB download once, of which
# about 75 MB is kept (headers, the signed runtime DLLs, the licences).
#
# NOTHING from the SDK is ever committed to this repository: it is public and
# the NVIDIA RTX SDK licence (section 4e) forbids putting the SDK under an
# open-source licence. Each person who builds Redline downloads it from NVIDIA
# under NVIDIA's licence (vvslov accepted it for this project), exactly like
# DXC above.
#
# Without it (no internet, a checksum mismatch, REDLINE_DLSS OFF, or not
# Windows) the game builds and runs exactly as before: the DLSS option says
# "not available" and the picture uses Redline's own temporal AA + upscaler.
# At run time the DLLs are only loaded on an NVIDIA graphics card, after
# Windows has checked NVIDIA's digital signature on them.
#
#   -DREDLINE_DLSS=OFF                  skip it entirely
#   -DREDLINE_STREAMLINE_ZIP=<file>     use a zip you already have (offline builds)
option(REDLINE_DLSS "Download NVIDIA Streamline and offer DLSS on NVIDIA RTX cards" ON)
set(REDLINE_STREAMLINE_ZIP "" CACHE FILEPATH "Already-downloaded streamline-sdk-v2.14.16.zip (optional)")

set(REDLINE_STREAMLINE_FOUND OFF)
if(WIN32 AND REDLINE_DLSS)
    set(_sl_version "2.14.16")
    set(_sl_sha "32041e51db0cab709a271b72a352281b690c2abbd669a827809401a5dd23956b")
    set(_sl_dir "${CMAKE_BINARY_DIR}/_deps/streamline-${_sl_version}")
    # The runtime: the loader (sl.interposer), its common plugin, the DLSS,
    # Frame Generation, Reflex and PC-latency plugins, and NVIDIA's DLSS
    # models. Production (signed) builds only; never the development ones.
    set(_sl_dlls sl.interposer.dll sl.common.dll sl.dlss.dll sl.dlss_g.dll sl.reflex.dll sl.pcl.dll
                 nvngx_dlss.dll nvngx_dlssg.dll)
    set(_sl_licences license.txt 3rd-party-licenses.md bin/x64/nvngx_dlss.license.txt bin/x64/reflex.license.txt)

    set(_sl_complete ON)
    foreach(_f include/sl.h include/sl_dlss.h ${_sl_licences})
        if(NOT EXISTS "${_sl_dir}/${_f}")
            set(_sl_complete OFF)
        endif()
    endforeach()
    foreach(_f ${_sl_dlls})
        if(NOT EXISTS "${_sl_dir}/bin/x64/${_f}")
            set(_sl_complete OFF)
        endif()
    endforeach()

    if(NOT _sl_complete)
        set(_sl_zip "${CMAKE_BINARY_DIR}/_deps/streamline-sdk-v${_sl_version}.zip")
        set(_sl_keep_zip OFF)
        if(REDLINE_STREAMLINE_ZIP AND EXISTS "${REDLINE_STREAMLINE_ZIP}")
            set(_sl_zip "${REDLINE_STREAMLINE_ZIP}")
            set(_sl_keep_zip ON)
            set(_code 0)
        else()
            message(STATUS "Redline: downloading NVIDIA Streamline ${_sl_version} for DLSS (276 MB, once)...")
            # Sum checked by hand: EXPECTED_HASH turns a failed download into a configure error.
            file(DOWNLOAD
                 "https://github.com/NVIDIA-RTX/Streamline/releases/download/v${_sl_version}/streamline-sdk-v${_sl_version}.zip"
                 "${_sl_zip}" STATUS _status TLS_VERIFY ON INACTIVITY_TIMEOUT 120)
            list(GET _status 0 _code)
            if(NOT _code EQUAL 0)
                list(GET _status 1 _why)
                message(WARNING "Redline: could not download NVIDIA Streamline (${_why}); DLSS will not be offered")
            endif()
        endif()
        if(_code EQUAL 0)
            file(SHA256 "${_sl_zip}" _got)
            if(_got STREQUAL _sl_sha)
                set(_patterns "include/*")
                foreach(_f ${_sl_dlls})
                    list(APPEND _patterns "bin/x64/${_f}")
                endforeach()
                list(APPEND _patterns ${_sl_licences})
                file(REMOVE_RECURSE "${_sl_dir}")
                file(ARCHIVE_EXTRACT INPUT "${_sl_zip}" DESTINATION "${_sl_dir}" PATTERNS ${_patterns})
            else()
                message(WARNING "Redline: NVIDIA Streamline checksum mismatch (${_got}); DLSS will not be offered")
            endif()
            if(NOT _sl_keep_zip)
                file(REMOVE "${_sl_zip}")
            endif()
        endif()
    endif()

    if(EXISTS "${_sl_dir}/include/sl.h" AND EXISTS "${_sl_dir}/bin/x64/sl.interposer.dll"
       AND EXISTS "${_sl_dir}/bin/x64/nvngx_dlss.dll")
        set(REDLINE_STREAMLINE_FOUND ON)
        set(REDLINE_STREAMLINE_INCLUDE "${_sl_dir}/include")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
        foreach(_f ${_sl_dlls})
            if(EXISTS "${_sl_dir}/bin/x64/${_f}")
                file(COPY "${_sl_dir}/bin/x64/${_f}" DESTINATION "${CMAKE_BINARY_DIR}/bin")
            endif()
        endforeach()
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin/licenses/nvidia-streamline")
        foreach(_f ${_sl_licences})
            if(EXISTS "${_sl_dir}/${_f}")
                file(COPY "${_sl_dir}/${_f}" DESTINATION "${CMAKE_BINARY_DIR}/bin/licenses/nvidia-streamline")
            endif()
        endforeach()
        message(STATUS "Redline: NVIDIA Streamline ${_sl_version} ready (DLSS on NVIDIA RTX cards)")
    endif()
endif()
