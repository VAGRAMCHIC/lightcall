cmake_minimum_required(VERSION 3.16)
project(lighicall VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Options
option(LIGHICALL_BUILD_TESTS "Build tests" ON)
option(LIGHICALL_BUILD_CLIENT "Build Qt client" ON)

# Dependencies
find_package(Opus REQUIRED)

if(LIGHICALL_BUILD_CLIENT)
    find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTORCC ON)
    set(CMAKE_AUTOUIC ON)
endif()

# Protocol library (shared between client and tests)
add_library(lighicall_protocol STATIC
    protocol/voice_protocol.cpp
)
target_include_directories(lighicall_protocol PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/protocol
)
target_compile_features(lighicall_protocol PUBLIC cxx_std_20)

# Client
if(LIGHICALL_BUILD_CLIENT)
    add_subdirectory(client)
endif()

# Tests
if(LIGHICALL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
