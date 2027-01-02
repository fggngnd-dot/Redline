# Whole-program optimisation for the game you play (engine list item 10).
#
#   REDLINE_LTO  link-time optimisation: the compiler sees the engine, the game and main.cpp
#                as one program when it links, so it can inline across files (a hot call from
#                the city update into a glm helper in another .cpp stops being a call).
#   REDLINE_PGO  profile-guided optimisation on top: build once with counters (GEN), play the
#                training runs in tools/pgo (they write how often each branch and call ran),
#                then link again with that profile (USE): hot code is laid out together and
#                inlined harder, cold code is kept small. AUTO = USE when a profile is there.
#
# Both only pay in the game itself, and LTO makes every program that links the game's
# libraries do the whole-program step again: the ~90 headless checks would each take minutes
# to link. So the "x64-ship" preset (CMakePresets.json) turns LTO on and the checks off, in
# its own build folder, sharing the x64-release folder's downloaded assets (see
# REDLINE_SHARE_ASSETS_FROM in cmake/Assets.cmake). x64-release, CI and the checks are unchanged.
option(REDLINE_LTO "Link-time optimisation of the engine and game (slower build, faster game)" OFF)
set(REDLINE_PGO "OFF" CACHE STRING "Profile-guided optimisation: OFF, GEN (instrumented build for training), USE, AUTO (USE if a profile exists)")
set_property(CACHE REDLINE_PGO PROPERTY STRINGS OFF GEN USE AUTO)
set(REDLINE_PGO_DIR "${CMAKE_BINARY_DIR}/pgo" CACHE PATH "Where the PGO profile (MSVC .pgd / GCC .gcda) is kept")

if(REDLINE_PGO AND NOT REDLINE_PGO STREQUAL "OFF" AND NOT REDLINE_LTO AND MSVC)
    message(STATUS "Redline: REDLINE_PGO needs REDLINE_LTO with MSVC; turning LTO on")
    set(REDLINE_LTO ON CACHE BOOL "" FORCE)
endif()

if(REDLINE_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT _redline_ipo OUTPUT _redline_ipo_why LANGUAGES C CXX)
    if(_redline_ipo)
        # Targets made from here on (engine, game, sandbox, meshoptimizer). Jolt and the other
        # downloaded libraries were made before this and keep their own setting.
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
        message(STATUS "Redline: link-time optimisation on")
    else()
        message(WARNING "Redline: link-time optimisation not supported here (${_redline_ipo_why}); building without it")
        set(REDLINE_LTO OFF CACHE BOOL "" FORCE)
    endif()
endif()

# Which profile step this configure does: "", GEN or USE.
set(REDLINE_PGO_MODE "")
if(REDLINE_PGO STREQUAL "GEN")
    set(REDLINE_PGO_MODE GEN)
elseif(REDLINE_PGO STREQUAL "USE" OR REDLINE_PGO STREQUAL "AUTO")
    set(_have_profile FALSE)
    if(NOT MSVC)
        file(GLOB_RECURSE _gcda "${REDLINE_PGO_DIR}/*.gcda")
        if(_gcda)
            set(_have_profile TRUE)
        endif()
    endif()
    if(MSVC AND EXISTS "${REDLINE_PGO_DIR}/RedlineSandbox.pgd")
        set(REDLINE_PGO_MODE USE)
    elseif(NOT MSVC AND _have_profile)
        set(REDLINE_PGO_MODE USE)
    elseif(REDLINE_PGO STREQUAL "USE")
        message(WARNING "Redline: REDLINE_PGO=USE but there is no profile in ${REDLINE_PGO_DIR} yet: "
                        "run tools/pgo/train.ps1 first (GCC/Clang: build with GEN, run the game, configure again). Building with LTO only.")
    endif()
endif()
if(REDLINE_PGO_MODE)
    message(STATUS "Redline: profile-guided optimisation ${REDLINE_PGO_MODE} (${REDLINE_PGO_DIR})")
    file(MAKE_DIRECTORY "${REDLINE_PGO_DIR}")
endif()

# Called for the game's own code (engine, game library, sandbox): adds the profile flags.
# With MSVC the profile is a link step only (/GL objects are the same for GEN and USE, so
# switching steps relinks without compiling again); GCC/Clang instrument at compile time.
function(redline_pgo_target target)
    if(NOT REDLINE_PGO_MODE)
        return()
    endif()
    get_target_property(_type ${target} TYPE)
    if(MSVC)
        if(_type STREQUAL "EXECUTABLE")
            if(REDLINE_PGO_MODE STREQUAL "GEN")
                target_link_options(${target} PRIVATE "/GENPROFILE:PGD=${REDLINE_PGO_DIR}/${target}.pgd")
                # The counters' runtime (pgort140.dll) ships with the compiler; the instrumented game
                # needs it beside it. Taken from the folder cl.exe is in, copied into bin/ at configure
                # time (a POST_BUILD step can only be added in the folder that made the target).
                get_filename_component(_cl_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
                if(EXISTS "${_cl_dir}/pgort140.dll")
                    file(COPY "${_cl_dir}/pgort140.dll" DESTINATION "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
                else()
                    message(WARNING "Redline: pgort140.dll not found beside ${CMAKE_CXX_COMPILER}: the training runs need it on PATH")
                endif()
            else()
                # A profile from older code still helps: functions that changed since are just
                # optimised without it (the linker says how many in a warning, LNK4xxx).
                target_link_options(${target} PRIVATE "/USEPROFILE:PGD=${REDLINE_PGO_DIR}/${target}.pgd")
            endif()
        endif()
    else()
        if(REDLINE_PGO_MODE STREQUAL "GEN")
            target_compile_options(${target} PRIVATE "-fprofile-generate=${REDLINE_PGO_DIR}" -fprofile-update=atomic)
            target_link_options(${target} PUBLIC "-fprofile-generate=${REDLINE_PGO_DIR}") # (and every program linking it)
        else()
            target_compile_options(${target} PRIVATE "-fprofile-use=${REDLINE_PGO_DIR}" -fprofile-partial-training
                                   -Wno-missing-profile -Wno-coverage-mismatch)
            target_link_options(${target} PUBLIC "-fprofile-use=${REDLINE_PGO_DIR}")
        endif()
    endif()
endfunction()
