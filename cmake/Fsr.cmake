# AMD FidelityFX Super Resolution (FSR), the temporal upscaler for graphics
# cards without DLSS: the GTX 1060 minimum and anything else that isn't a
# GeForce RTX. Pinned to one commit of AMD's FidelityFX SDK on GitHub and
# fetched the first time you configure on Windows (about 58 MB: five headers,
# AMD's signed loader and upscaler DLLs, and their licence).
#
# NOTHING from the SDK is committed to this repository. The headers are MIT;
# the two DLLs are AMD's binary-only licence (Kits/FidelityFX/docs/license.md:
# redistribution in binary form with its notice, no reverse engineering), so
# the licence is copied next to them into bin/licenses/amd-fidelityfx/ and
# ships with every build that carries them.
#
# Without it (no internet, a checksum mismatch, REDLINE_FSR OFF, not Windows)
# the game builds and runs as before: the resolution scale uses Redline's own
# temporal AA + sharpening upscaler. At run time the DLLs load only when DLSS
# isn't running and the resolution scale is below native.
#
#   -DREDLINE_FSR=OFF   skip it entirely
option(REDLINE_FSR "Download AMD FidelityFX FSR and use it as the upscaler on cards without DLSS" ON)

set(REDLINE_FSR_FOUND OFF)
if(WIN32 AND REDLINE_FSR)
    set(_fsr_commit "7539ae8b6568ad29ed78a753404351daf3b5cca7") # FidelityFX SDK main, 2025-10-28 (upscaler API 4.1.2)
    set(_fsr_dir "${CMAKE_BINARY_DIR}/_deps/fidelityfx-${_fsr_commit}")
    # path in the SDK | sha256 (checked by hand)
    set(_fsr_files
        "Kits/FidelityFX/api/include/ffx_api.h|4d9dcf243ef5efbf03340a02f16b51a22053243a22e8a9a0b3ce91c26982b4bf"
        "Kits/FidelityFX/api/include/ffx_api_types.h|53f07c113a9ba493f297656e4481b6539aed0afc9f3cc8da682aa477d270c46c"
        "Kits/FidelityFX/api/include/ffx_api_loader.h|18d1901dbbc881e8131b91c65ad44bb3b4a1de6c31435d5b75236f16727ba80e"
        "Kits/FidelityFX/api/include/dx12/ffx_api_dx12.h|c9afbc3c4c673723e9e5369a666f0ff54560543b5a93537f8ff453bf1c3bf530"
        "Kits/FidelityFX/upscalers/include/ffx_upscale.h|13091e7fe5fd9c82b1fb7c044b9f08f664d9653f599d2ea500738709236fca4d"
        "Kits/FidelityFX/docs/license.md|32357259b965d6a8001e9e508ba60eda6034027c5923a7d226ffbaff813c2bfb"
        "Kits/FidelityFX/signedbin/amd_fidelityfx_loader_dx12.dll|e2191d3c0828be45eb8affd4e3ec0378f2293adc345b772a7170edcf3b021ecb"
        "Kits/FidelityFX/signedbin/amd_fidelityfx_upscaler_dx12.dll|aad4fccccb29084a655f9a4f9f613bd22c8c03fb4a0f8840148cc6543b4ccace")
    set(_fsr_ok ON)
    foreach(_entry ${_fsr_files})
        string(REPLACE "|" ";" _parts "${_entry}")
        list(GET _parts 0 _path)
        list(GET _parts 1 _sha)
        set(_dest "${_fsr_dir}/${_path}")
        if(EXISTS "${_dest}")
            file(SHA256 "${_dest}" _got)
            if(_got STREQUAL _sha)
                continue()
            endif()
        endif()
        file(DOWNLOAD
             "https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/${_fsr_commit}/${_path}"
             "${_dest}" STATUS _status TLS_VERIFY ON INACTIVITY_TIMEOUT 120 EXPECTED_HASH SHA256=${_sha})
        list(GET _status 0 _code)
        if(NOT _code EQUAL 0)
            list(GET _status 1 _why)
            message(WARNING "Redline: could not download AMD FidelityFX (${_path}: ${_why}); FSR will not be offered")
            file(REMOVE "${_dest}")
            set(_fsr_ok OFF)
            break()
        endif()
    endforeach()
    if(_fsr_ok)
        set(REDLINE_FSR_FOUND ON)
        set(REDLINE_FSR_INCLUDE "${_fsr_dir}/Kits/FidelityFX")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin" "${CMAKE_BINARY_DIR}/bin/licenses/amd-fidelityfx")
        file(COPY "${_fsr_dir}/Kits/FidelityFX/signedbin/amd_fidelityfx_loader_dx12.dll"
                  "${_fsr_dir}/Kits/FidelityFX/signedbin/amd_fidelityfx_upscaler_dx12.dll"
             DESTINATION "${CMAKE_BINARY_DIR}/bin")
        file(COPY "${_fsr_dir}/Kits/FidelityFX/docs/license.md" DESTINATION "${CMAKE_BINARY_DIR}/bin/licenses/amd-fidelityfx")
    endif()
endif()
