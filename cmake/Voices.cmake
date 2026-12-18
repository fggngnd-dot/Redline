# Downloads the police radio's voices the first time you configure, into
# bin/assets/voices next to the game: Piper, an offline neural text-to-speech
# program (MIT licence, run by the game as a separate program), and four
# voices trained on public-domain recordings. About 330 MB, once; checked
# against SHA-256 sums. Without them (no internet, or REDLINE_DOWNLOAD_VOICES
# OFF) the radio uses the voice built into Windows instead.
option(REDLINE_DOWNLOAD_VOICES "Download the Piper neural voices for the police radio (about 330 MB)" ON)

set(REDLINE_VOICE_DIR "${CMAKE_BINARY_DIR}/bin/assets/voices")
set(_piper_release "https://github.com/rhasspy/piper/releases/download/2023.11.14-2")
# The voices, pinned to one commit of rhasspy/piper-voices on Hugging Face.
set(_voice_base "https://huggingface.co/rhasspy/piper-voices/resolve/890beba2eedb4aa016bdea94cd4f8b0b47dfd359/en/en_US")
set(_voices
    "en_US-ljspeech-high.onnx 5d4f08ba6a2a48c44592eed3ce56bf85e9de3dd4e20df90541ae68a8310c029a ljspeech/high"
    "en_US-ljspeech-high.onnx.json 7e1f4634af596d83cca997fb7a931ba80b70f8a316a2655ee69c55365e0ace14 ljspeech/high"
    "en_US-john-medium.onnx 789c6c875726e627ddee93d51d8727859abe9c091c3d141591f4b83c2072e988 john/medium"
    "en_US-john-medium.onnx.json af60f177b6b550f3d7a302720c0fb89e7f94a82b5dca464775ef63b1c69ba09a john/medium"
    "en_US-bryce-medium.onnx dc9caa6c313199ffb5ac698b6e542fa6cba388aeaf2731e25262e33b9810aef1 bryce/medium"
    "en_US-bryce-medium.onnx.json 7ceb1bc4af6d4e41b6d1edbb86c67e91e01eaa71f66db4cd0ae92ac704d415be bryce/medium"
    "en_US-kristin-medium.onnx 5849957f929cbf720c258f8458692d6103fff2f0e3d3b19c8259474bb06a18d4 kristin/medium"
    "en_US-kristin-medium.onnx.json 5681426d4aead22195de70531eeeeddb46493cfaffc5764b2ea3db73428b651c kristin/medium"
)

# Downloads `url` to `path` unless it's already there and checked; returns ok/failed in `result`.
function(redline_fetch_checked url path sha result)
    if(EXISTS "${path}" AND EXISTS "${path}.ok")
        file(READ "${path}.ok" _stamp)
        if(_stamp STREQUAL sha)
            set(${result} ON PARENT_SCOPE)
            return()
        endif()
    endif()
    # Sum checked by hand: EXPECTED_HASH turns a failed download into a configure error.
    foreach(_try RANGE 1)
        file(DOWNLOAD "${url}" "${path}.part" STATUS _status TLS_VERIFY ON INACTIVITY_TIMEOUT 60)
        list(GET _status 0 _code)
        if(_code EQUAL 0)
            file(SHA256 "${path}.part" _got)
            if(NOT _got STREQUAL sha)
                set(_code 1)
                set(_status "1;checksum mismatch")
            endif()
        endif()
        if(_code EQUAL 0)
            break()
        endif()
    endforeach()
    if(_code EQUAL 0)
        file(RENAME "${path}.part" "${path}")
        file(WRITE "${path}.ok" "${sha}")
        set(${result} ON PARENT_SCOPE)
    else()
        file(REMOVE "${path}.part")
        list(GET _status 1 _why)
        message(WARNING "Redline: could not download ${url} (${_why})")
        set(${result} OFF PARENT_SCOPE)
    endif()
endfunction()

if(REDLINE_DOWNLOAD_VOICES)
    if(WIN32)
        set(_piper_archive "piper_windows_amd64.zip")
        set(_piper_sha "f3c58906402b24f3a96d92145f58acba6d86c9b5db896d207f78dc80811efcea")
        set(_piper_exe "piper.exe")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        set(_piper_archive "piper_linux_x86_64.tar.gz")
        set(_piper_sha "a50cb45f355b7af1f6d758c1b360717877ba0a398cc8cbe6d2a7a3a26e225992")
        set(_piper_exe "piper")
    else()
        set(_piper_archive "")
    endif()

    if(_piper_archive)
        if(NOT EXISTS "${REDLINE_VOICE_DIR}/piper/${_piper_exe}" OR NOT EXISTS "${REDLINE_VOICE_DIR}/piper/.ok")
            message(STATUS "Redline: downloading the police radio's voices (Piper, about 330 MB, first time only)...")
        endif()
        file(MAKE_DIRECTORY "${REDLINE_VOICE_DIR}")
        set(_archive_path "${CMAKE_BINARY_DIR}/_downloads/${_piper_archive}")
        redline_fetch_checked("${_piper_release}/${_piper_archive}" "${_archive_path}" ${_piper_sha} _ok)
        if(_ok AND NOT EXISTS "${REDLINE_VOICE_DIR}/piper/.ok")
            file(ARCHIVE_EXTRACT INPUT "${_archive_path}" DESTINATION "${REDLINE_VOICE_DIR}")
            file(WRITE "${REDLINE_VOICE_DIR}/piper/.ok" "${_piper_sha}")
        endif()
        set(_failed 0)
        foreach(_line IN LISTS _voices)
            string(REPLACE " " ";" _f "${_line}")
            list(GET _f 0 _name)
            list(GET _f 1 _sha)
            list(GET _f 2 _dir)
            redline_fetch_checked("${_voice_base}/${_dir}/${_name}" "${REDLINE_VOICE_DIR}/${_name}" ${_sha} _ok)
            if(NOT _ok)
                math(EXPR _failed "${_failed} + 1")
            endif()
        endforeach()
        if(_failed GREATER 0)
            message(WARNING "Redline: ${_failed} voice file(s) missing; the police radio uses the system voice. "
                            "Configure again (Project > Configure Cache in Visual Studio) to retry.")
        endif()
    else()
        message(STATUS "Redline: no Piper build for this platform; the police radio uses the system voice")
    endif()
endif()
