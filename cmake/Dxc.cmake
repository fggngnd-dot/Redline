# The DirectX Shader Compiler (DXC, Microsoft, MIT/LLVM licence), pinned from
# NuGet the first time you configure on Windows: about 53 MB once. With it the
# Direct3D 12 renderer compiles its shaders as Shader Model 6 (DXIL), the
# road to wave intrinsics, ray tracing and mesh shaders. dxcompiler.dll and
# dxil.dll (which signs the shaders) go next to the game. Without them (no
# internet, or REDLINE_DXC OFF) the game uses the old compiler (FXC,
# Shader Model 5.0) that ships with Windows, exactly as before.
option(REDLINE_DXC "Download DXC and compile Direct3D 12 shaders as Shader Model 6" ON)

set(REDLINE_DXC_FOUND OFF)
if(WIN32 AND REDLINE_DXC)
    set(_dxc_version "1.9.2609.5")
    set(_dxc_sha "73cfa082245918c2cc1ec6740250eb7377e83a757b3b3a3e16e0d71535bfbfc3")
    set(_dxc_dir "${CMAKE_BINARY_DIR}/_deps/dxc-${_dxc_version}")
    set(_dxc_pkg "${CMAKE_BINARY_DIR}/_deps/dxc-${_dxc_version}.nupkg")
    if(NOT EXISTS "${_dxc_dir}/build/native/include/dxcapi.h")
        # Sum checked by hand: EXPECTED_HASH turns a failed download into a configure error.
        file(DOWNLOAD
             "https://api.nuget.org/v3-flatcontainer/microsoft.direct3d.dxc/${_dxc_version}/microsoft.direct3d.dxc.${_dxc_version}.nupkg"
             "${_dxc_pkg}" STATUS _status TLS_VERIFY ON INACTIVITY_TIMEOUT 60)
        list(GET _status 0 _code)
        if(_code EQUAL 0)
            file(SHA256 "${_dxc_pkg}" _got)
            if(_got STREQUAL _dxc_sha)
                file(ARCHIVE_EXTRACT INPUT "${_dxc_pkg}" DESTINATION "${_dxc_dir}"
                     PATTERNS "build/native/include/*" "build/native/bin/x64/dxcompiler.dll"
                              "build/native/bin/x64/dxil.dll" "LICENSE-LLVM.txt" "LICENCE-MIT.txt")
            else()
                message(WARNING "Redline: DXC download checksum mismatch; shaders stay on Shader Model 5")
            endif()
            file(REMOVE "${_dxc_pkg}")
        else()
            list(GET _status 1 _why)
            message(WARNING "Redline: could not download DXC (${_why}); shaders stay on Shader Model 5")
        endif()
    endif()
    if(EXISTS "${_dxc_dir}/build/native/include/dxcapi.h" AND EXISTS "${_dxc_dir}/build/native/bin/x64/dxil.dll")
        set(REDLINE_DXC_FOUND ON)
        set(REDLINE_DXC_INCLUDE "${_dxc_dir}/build/native/include")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
        file(COPY "${_dxc_dir}/build/native/bin/x64/dxcompiler.dll" "${_dxc_dir}/build/native/bin/x64/dxil.dll"
             DESTINATION "${CMAKE_BINARY_DIR}/bin")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin/licenses/dxc")
        file(COPY "${_dxc_dir}/LICENSE-LLVM.txt" "${_dxc_dir}/LICENCE-MIT.txt"
             DESTINATION "${CMAKE_BINARY_DIR}/bin/licenses/dxc")
    endif()
endif()
