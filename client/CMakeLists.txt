set(CLIENT_SOURCES
    src/main.cpp
    src/app/call_controller.cpp
    src/audio/audio_engine.cpp
    src/audio/opus_codec.cpp
    src/audio/jitter_buffer.cpp
    src/net/udp_socket.cpp
    src/net/stun_client.cpp
    src/net/network_engine.cpp
    src/signaling/signaling_client.cpp
    src/ui/main_window.cpp
)

add_executable(lighicall_client ${CLIENT_SOURCES})

target_include_directories(lighicall_client PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/audio
    ${CMAKE_CURRENT_SOURCE_DIR}/src/net
    ${CMAKE_CURRENT_SOURCE_DIR}/src/signaling
    ${CMAKE_SOURCE_DIR}/protocol
)

target_link_libraries(lighicall_client PRIVATE
    lighicall_protocol
    Opus::opus
    Qt6::Widgets
    Qt6::Network
    Qt6::WebSockets
)

if(WIN32)
    target_link_libraries(lighicall_client PRIVATE ws2_32)
endif()

# Warnings
if(MSVC)
    target_compile_options(lighicall_client PRIVATE /W4)
else()
    target_compile_options(lighicall_client PRIVATE -Wall -Wextra -Wpedantic)
endif()
