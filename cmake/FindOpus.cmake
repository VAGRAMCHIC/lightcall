# FindOpus.cmake — works with both CMake package config and pkg-config / manual paths
#
# Sets:
#   Opus_FOUND
#   Opus::opus  (imported target)

if(TARGET Opus::opus)
    set(Opus_FOUND TRUE)
    return()
endif()

# 1. Try official CMake package
find_package(Opus QUIET NO_MODULE)

if(Opus_FOUND AND TARGET Opus::opus)
    return()
endif()

# 2. Try pkg-config
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PC_OPUS QUIET opus)
endif()

# 3. Manual search
find_path(OPUS_INCLUDE_DIR
    NAMES opus/opus.h
    HINTS
        ${PC_OPUS_INCLUDEDIR}
        ${PC_OPUS_INCLUDE_DIRS}
        ENV OPUS_ROOT
        ${OPUS_ROOT}
    PATH_SUFFIXES include
)

find_library(OPUS_LIBRARY
    NAMES opus
    HINTS
        ${PC_OPUS_LIBDIR}
        ${PC_OPUS_LIBRARY_DIRS}
        ENV OPUS_ROOT
        ${OPUS_ROOT}
    PATH_SUFFIXES lib lib64
)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(Opus
    REQUIRED_VARS OPUS_LIBRARY OPUS_INCLUDE_DIR
)

if(Opus_FOUND AND NOT TARGET Opus::opus)
    add_library(Opus::opus UNKNOWN IMPORTED)
    set_target_properties(Opus::opus PROPERTIES
        IMPORTED_LOCATION             "${OPUS_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${OPUS_INCLUDE_DIR}"
    )
    if(PC_OPUS_CFLAGS_OTHER)
        set_property(TARGET Opus::opus APPEND PROPERTY
            INTERFACE_COMPILE_OPTIONS "${PC_OPUS_CFLAGS_OTHER}")
    endif()
endif()

mark_as_advanced(OPUS_INCLUDE_DIR OPUS_LIBRARY)
