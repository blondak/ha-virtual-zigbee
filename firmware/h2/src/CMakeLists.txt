# This file was automatically generated for projects
# without default 'CMakeLists.txt' file.

FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.*)

idf_component_register(
    SRCS ${app_sources}
    INCLUDE_DIRS ${CMAKE_SOURCE_DIR}/../../lib/zigbee_mirror/include
    REQUIRES
        app_update
        esp_driver_uart
        esp_driver_usb_serial_jtag
        esp_timer
        ieee802154
        mbedtls
        nvs_flash
)
