# LighiCall — musl toolchain file
#
# Usage:
#   cmake -B build-musl -DCMAKE_TOOLCHAIN_FILE=cmake/musl-toolchain.cmake
#   cmake --build build-musl -j
#
# You can override the prefix:
#   cmake -B build-musl \
#     -DCMAKE_TOOLCHAIN_FILE=cmake/musl-toolchain.cmake \
#     -DMUSL_ROOT=/path/to/musl-cross
#
# Expected layout (common for musl-cross-make / alpine / custom):
#   ${MUSL_ROOT}/bin/${TRIPLE}-gcc
#   ${MUSL_ROOT}/bin/${TRIPLE}-g++
#   ${MUSL_ROOT}/${TRIPLE}/sysroot   (optional)

# ---------------------------------------------------------------------------
# Configurable knobs
# ---------------------------------------------------------------------------

# Target triple (change if you use a different one)
if(NOT DEFINED MUSL_TRIPLE)
    set(MUSL_TRIPLE "x86_64-linux-musl" CACHE STRING "Musl target triple")
endif()

# Root of the musl cross-toolchain
if(NOT DEFINED MUSL_ROOT)
    # Common locations — first existing wins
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
        "Install a musl cross-compiler or pass -DMUSL_ROOT=/path/to/toolchain")
endif()

set(MUSL_PREFIX "${MUSL_ROOT}/bin/${MUSL_TRIPLE}-")

# ---------------------------------------------------------------------------
# CMake toolchain basics
# ---------------------------------------------------------------------------

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER   "${MUSL_PREFIX}gcc"   CACHE FILEPATH "C compiler")
set(CMAKE_CXX_COMPILER "${MUSL_PREFIX}g++"   CACHE FILEPATH "C++ compiler")
set(CMAKE_ASM_COMPILER "${MUSL_PREFIX}gcc"   CACHE FILEPATH "ASM compiler")

set(CMAKE_AR      "${MUSL_PREFIX}ar"      CACHE FILEPATH "Archiver")
set(CMAKE_RANLIB  "${MUSL_PREFIX}ranlib"  CACHE FILEPATH "Ranlib")
set(CMAKE_NM      "${MUSL_PREFIX}nm"      CACHE FILEPATH "Nm")
set(CMAKE_STRIP   "${MUSL_PREFIX}strip"   CACHE FILEPATH "Strip")
set(CMAKE_OBJCOPY "${MUSL_PREFIX}objcopy" CACHE FILEPATH "Objcopy")
set(CMAKE_OBJDUMP "${MUSL_PREFIX}objdump" CACHE FILEPATH "Objdump")

# Sysroot (if the toolchain provides one)
set(_sysroot "${MUSL_ROOT}/${MUSL_TRIPLE}/sysroot")
if(EXISTS "${_sysroot}")
    set(CMAKE_SYSROOT "${_sysroot}")
    set(CMAKE_FIND_ROOT_PATH "${_sysroot}")
else()
    # Some toolchains install headers/libs directly under the triple dir
    set(_alt "${MUSL_ROOT}/${MUSL_TRIPLE}")
    if(EXISTS "${_alt}")
        set(CMAKE_FIND_ROOT_PATH "${_alt}")
    endif()
endif()

# Search behaviour: never pick up host libraries by accident
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# ---------------------------------------------------------------------------
# Flags tuned for small static-friendly binaries
# ---------------------------------------------------------------------------

# Prefer static linking against musl when possible
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "")

# Size / performance balance
set(CMAKE_C_FLAGS_INIT   "-pipe -fno-plt")
set(CMAKE_CXX_FLAGS_INIT "-pipe -fno-plt")

# Release defaults
set(CMAKE_C_FLAGS_RELEASE_INIT   "-O2 -DNDEBUG -ffunction-sections -fdata-sections")
set(CMAKE_CXX_FLAGS_RELEASE_INIT "-O2 -DNDEBUG -ffunction-sections -fdata-sections")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE_INIT "-Wl,--gc-sections -s")

# ---------------------------------------------------------------------------
# Helpful status
# ---------------------------------------------------------------------------

message(STATUS "LighiCall musl toolchain")
message(STATUS "  triple   : ${MUSL_TRIPLE}")
message(STATUS "  root     : ${MUSL_ROOT}")
message(STATUS "  cc       : ${CMAKE_C_COMPILER}")
message(STATUS "  cxx      : ${CMAKE_CXX_COMPILER}")
if(CMAKE_SYSROOT)
    message(STATUS "  sysroot  : ${CMAKE_SYSROOT}")
endif()
