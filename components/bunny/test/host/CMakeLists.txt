cmake_minimum_required(VERSION 3.16)
project(BunnyHostTests C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions(BUNNY_HOST_TEST=1)

if(MSVC)
    add_compile_definitions(
        _CRT_SECURE_NO_WARNINGS
        __builtin_strlen=strlen
    )
    add_compile_options(/W3 /EHsc)
else()
    add_compile_options(-Wall -Wextra)
endif()

set(BUNNY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../..")
set(ARDUINO_JSON_DIR "${ROOT_DIR}/managed_components/bblanchon__arduinojson/src")

include_directories(
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
    "${BUNNY_DIR}"
    "${BUNNY_DIR}/include"
    "${ARDUINO_JSON_DIR}"
)

set(FIRMWARE_SRCS
    "${BUNNY_DIR}/protocol/protocol.cpp"
    "${BUNNY_DIR}/protocol/bcp_envelope.cpp"
    "${BUNNY_DIR}/protocol/dedup_cache.cpp"
    "${BUNNY_DIR}/protocol/type_converter.cpp"
    "${BUNNY_DIR}/runtime/dispatcher.cpp"
    "${BUNNY_DIR}/registry/registry.cpp"
    "${BUNNY_DIR}/capabilities/command_capability.cpp"
    "${BUNNY_DIR}/capabilities/sensor_capability.cpp"
    "${BUNNY_DIR}/capabilities/state_capability.cpp"
    "${BUNNY_DIR}/capabilities/event_capability.cpp"
    "${BUNNY_DIR}/builder/builders.cpp"
)

set(TEST_SRCS
    "stubs/config_stub.cpp"
    "stubs/network_stub.cpp"
    "test_dedup.cpp"
    "test_type_converter.cpp"
    "test_bcp_envelope.cpp"
    "test_protocol.cpp"
    "test_dispatcher.cpp"
    "test_registry.cpp"
    "test_runner.cpp"
)

add_executable(bunny_host_tests ${FIRMWARE_SRCS} ${TEST_SRCS})

enable_testing()
add_test(NAME bunny_host_tests COMMAND bunny_host_tests)
