add_executable(lighicall_tests
    test_protocol.cpp
    test_ring_buffer.cpp
)

target_include_directories(lighicall_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/protocol
    ${CMAKE_SOURCE_DIR}/client/src/audio
)

target_link_libraries(lighicall_tests PRIVATE
    lighicall_protocol
)

add_test(NAME protocol_tests COMMAND lighicall_tests)
