# Microsoft DirectStorage 1.4.0, pinned from NuGet the first time you
# configure on Windows (about 4.5 MB). With it the Direct3D 12 renderer reads
# the texture cache straight from disk into video memory, decompressing
# GDeflate on the GPU, instead of reading files on the CPU and copying them
# through an upload buffer (perf Q4). dstorage.dll and dstoragecore.dll (the
# only files the SDK licence lets us pass on) go next to the game; they are
# never committed to the repository. The headers are MIT (LICENSE-CODE.txt).
# The game loads dstorage.dll at run time: without it (no internet, or
# REDLINE_DIRECTSTORAGE OFF) textures load the old way, exactly as before.
option(REDLINE_DIRECTSTORAGE "Download DirectStorage and load textures with it (Direct3D 12)" ON)

set(REDLINE_DIRECTSTORAGE_FOUND OFF)
if(WIN32 AND REDLINE_DIRECTSTORAGE)
    set(_ds_version "1.4.0")
    set(_ds_sha "0838e7f71b14acfbd1ac7ecc5e943f6c95e4f4e679e8a67f8ff6e7c102414321")
    set(_ds_dir "${CMAKE_BINARY_DIR}/_deps/directstorage-${_ds_version}")
    set(_ds_pkg "${CMAKE_BINARY_DIR}/_deps/directstorage-${_ds_version}.nupkg")
    if(NOT EXISTS "${_ds_dir}/native/include/dstorage.h")
        # Sum checked by hand (sha256 of the NuGet package).
        file(DOWNLOAD
             "https://api.nuget.org/v3-flatcontainer/microsoft.direct3d.directstorage/${_ds_version}/microsoft.direct3d.directstorage.${_ds_version}.nupkg"
             "${_ds_pkg}" STATUS _status TLS_VERIFY ON INACTIVITY_TIMEOUT 60)
        list(GET _status 0 _code)
        if(_code EQUAL 0)
            file(SHA256 "${_ds_pkg}" _got)
            if(_got STREQUAL _ds_sha)
                file(ARCHIVE_EXTRACT INPUT "${_ds_pkg}" DESTINATION "${_ds_dir}"
                     PATTERNS "native/include/*" "native/bin/x64/dstorage.dll" "native/bin/x64/dstoragecore.dll"
                              "LICENSE.txt" "LICENSE-CODE.txt" "NOTICES.txt")
            else()
                message(WARNING "Redline: DirectStorage download checksum mismatch; textures load the old way")
            endif()
            file(REMOVE "${_ds_pkg}")
        else()
            list(GET _status 1 _why)
            message(WARNING "Redline: could not download DirectStorage (${_why}); textures load the old way")
        endif()
    endif()
    if(EXISTS "${_ds_dir}/native/include/dstorage.h" AND EXISTS "${_ds_dir}/native/bin/x64/dstoragecore.dll")
        set(REDLINE_DIRECTSTORAGE_FOUND ON)
        set(REDLINE_DIRECTSTORAGE_INCLUDE "${_ds_dir}/native/include")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
        file(COPY "${_ds_dir}/native/bin/x64/dstorage.dll" "${_ds_dir}/native/bin/x64/dstoragecore.dll"
             DESTINATION "${CMAKE_BINARY_DIR}/bin")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin/licenses/directstorage")
        file(COPY "${_ds_dir}/LICENSE.txt" "${_ds_dir}/LICENSE-CODE.txt" "${_ds_dir}/NOTICES.txt"
             DESTINATION "${CMAKE_BINARY_DIR}/bin/licenses/directstorage")
    endif()
endif()
