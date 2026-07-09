# This file was automatically generated for projects
# without default 'CMakeLists.txt' file.

FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.*)

idf_component_register(SRCS ${app_sources} REQUIRES app_update esp_driver_uart esp_driver_usb_serial_jtag esp_http_client esp_websocket_client mbedtls)
