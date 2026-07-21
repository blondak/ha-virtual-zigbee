cmake_minimum_required(VERSION 3.16)

project(zigbee_mirror_native_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(zigbee_mirror_core
    lib/zigbee_mirror/src/bridge_logic.cpp
    lib/zigbee_mirror/src/config.cpp
    lib/zigbee_mirror/src/ha_rest_api.cpp
    lib/zigbee_mirror/src/ha_ws_messages.cpp
    lib/zigbee_mirror/src/json.cpp
    lib/zigbee_mirror/src/mapping.cpp
    lib/zigbee_mirror/src/mqtt_telemetry.cpp
    lib/zigbee_mirror/src/ota_protocol.cpp
    lib/zigbee_mirror/src/update_manifest.cpp
    lib/zigbee_mirror/src/uart_frame.cpp
    lib/zigbee_mirror/src/zigbee_endpoint_plan.cpp
)

target_include_directories(zigbee_mirror_core
    PUBLIC
        lib/zigbee_mirror/include
)

target_compile_options(zigbee_mirror_core
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

add_executable(native_tests
    tests/native/run_tests.cpp
)

target_link_libraries(native_tests
    PRIVATE
        zigbee_mirror_core
)

target_compile_options(native_tests
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)
