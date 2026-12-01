# LighiCall — musl toolchain file
#
# Usage:
#   cmake -B build-musl -DCMAKE_TOOLCHAIN_FILE=cmake/musl-toolchain.cmake
#   cmake --build build-musl -j
#
# Override:
#   -DMUSL_ROOT=/path/to/toolchain
#   -DMUSL_TRIPLE=x86_64-linux-musl
#
# Note: Void Linux and Alpine are already musl-based.
#       For native builds there you usually don't need this file:
#         cmake -B build -DCMAKE_BUILD_TYPE=Release -DLIGHICALL_BUILD_CLIENT=OFF

# ---------------------------------------------------------------------------
# Configurable knobs
# ---------------------------------------------------------------------------

if(NOT DEFINED MUSL_TRIPLE)
    set(MUSL_TRIPLE "x86_64-linux-musl" CACHE STRING "Musl target triple")
endif()

if(NOT DEFINED MUSL_ROOT)
    foreach(_cand
        "$ENV{HOME}/musl-cross"
        "/opt/musl-cross"
        "/usr/local/musl"
        "/usr")
        if(EXISTS "${_cand}/bin/${MUSL_TRIPLE}-gcc")
            set(MUSL_ROOT "${_cand}" CACHE PATH "Musl toolchain root")
            break()
        endif()
    endforeach()
endif()

if(NOT MUSL_ROOT)
    message(FATAL_ERROR
        "MUSL_ROOT not set and toolchain not found automatically.\n"
        "Install a musl cross-compiler or pass -DMUSL_ROOT=/path/to/toolchain\n"
        "On Void/Alpine (native musl) just build without this toolchain file.")
endif()

set(MUSL_PREFIX "${MUSL_ROOT}/bin/${MUSL_TRIPLE}-")

# ---------------------------------------------------------------------------
# Helper: pick first existing tool
# ---------------------------------------------------------------------------
function(musl_find_tool OUT_VAR)
    set(_found "")
    foreach(cand IN LISTS ARGN)
        if(EXISTS "${cand}" AND NOT IS_DIRECTORY "${cand}")
            set(_found "${cand}")
            break()
        endif()
        # also allow bare names that may be in PATH (for host fallbacks)
        if(NOT IS_ABSOLUTE "${cand}")
            find_program(_prog NAMES "${cand}" NO_CACHE)
            if(_prog)
                set(_found "${_prog}")
                break()
            endif()
        endif()
    endforeach()
    if(NOT _found)
        message(WARNING "Tool not found for ${OUT_VAR}, tried: ${ARGN}")
    endif()
    set(${OUT_VAR} "${_found}" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------
# CMake toolchain basics
# ---------------------------------------------------------------------------

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER   "${MUSL_PREFIX}gcc" CACHE FILEPATH "C compiler")
set(CMAKE_CXX_COMPILER "${MUSL_PREFIX}g++" CACHE FILEPATH "C++ compiler")
set(CMAKE_ASM_COMPILER "${MUSL_PREFIX}gcc" CACHE FILEPATH "ASM compiler")

# binutils: try prefixed names used by different distros, then host tools
musl_find_tool(_AR
    "${MUSL_PREFIX}ar"
    "${MUSL_PREFIX}gcc-ar"
    "${MUSL_ROOT}/bin/${MUSL_TRIPLE}-gcc-ar"
    "ar")
musl_find_tool(_RANLIB
    "${MUSL_PREFIX}ranlib"
    "${MUSL_PREFIX}gcc-ranlib"
    "ranlib")
musl_find_tool(_NM
    "${MUSL_PREFIX}nm"
    "${MUSL_PREFIX}gcc-nm"
    "nm")
musl_find_tool(_STRIP
    "${MUSL_PREFIX}strip"
    "strip")
musl_find_tool(_OBJCOPY
    "${MUSL_PREFIX}objcopy"
    "objcopy")
musl_find_tool(_OBJDUMP
    "${MUSL_PREFIX}objdump"
    "objdump")

set(CMAKE_AR      "${_AR}"      CACHE FILEPATH "Archiver" FORCE)
set(CMAKE_RANLIB  "${_RANLIB}"  CACHE FILEPATH "Ranlib" FORCE)
set(CMAKE_NM      "${_NM}"      CACHE FILEPATH "Nm" FORCE)
set(CMAKE_STRIP   "${_STRIP}"   CACHE FILEPATH "Strip" FORCE)
set(CMAKE_OBJCOPY "${_OBJCOPY}" CACHE FILEPATH "Objcopy" FORCE)
set(CMAKE_OBJDUMP "${_OBJDUMP}" CACHE FILEPATH "Objdump" FORCE)

# Sysroot (optional)
set(_sysroot "${MUSL_ROOT}/${MUSL_TRIPLE}/sysroot")
if(EXISTS "${_sysroot}")
    set(CMAKE_SYSROOT "${_sysroot}")
    set(CMAKE_FIND_ROOT_PATH "${_sysroot}")
else()
    set(_alt "${MUSL_ROOT}/${MUSL_TRIPLE}")
    if(EXISTS "${_alt}")
        set(CMAKE_FIND_ROOT_PATH "${_alt}")
    endif()
endif()

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# ---------------------------------------------------------------------------
# Flags
# ---------------------------------------------------------------------------

# Static only when we are sure it's a real cross (not Void host gcc named *-musl-*)
# On Void the "cross" compiler is often the same as host; -static still works with musl.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "")

set(CMAKE_C_FLAGS_INIT   "-pipe -fno-plt")
set(CMAKE_CXX_FLAGS_INIT "-pipe -fno-plt")

set(CMAKE_C_FLAGS_RELEASE_INIT   "-O2 -DNDEBUG -ffunction-sections -fdata-sections")
set(CMAKE_CXX_FLAGS_RELEASE_INIT "-O2 -DNDEBUG -ffunction-sections -fdata-sections")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE_INIT "-Wl,--gc-sections -s")

# ---------------------------------------------------------------------------
# Status
# ---------------------------------------------------------------------------

message(STATUS "LighiCall musl toolchain")
message(STATUS "  triple   : ${MUSL_TRIPLE}")
message(STATUS "  root     : ${MUSL_ROOT}")
message(STATUS "  cc       : ${CMAKE_C_COMPILER}")
message(STATUS "  cxx      : ${CMAKE_CXX_COMPILER}")
message(STATUS "  ar       : ${CMAKE_AR}")
message(STATUS "  ranlib   : ${CMAKE_RANLIB}")
if(CMAKE_SYSROOT)
    message(STATUS "  sysroot  : ${CMAKE_SYSROOT}")
endif()
