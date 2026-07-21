# This file was automatically generated for projects
# without default 'CMakeLists.txt' file.

FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.*)

idf_component_register(
    SRCS ${app_sources}
    INCLUDE_DIRS
        ${CMAKE_SOURCE_DIR}/.generated/web_assets
        ${CMAKE_SOURCE_DIR}/../../lib/zigbee_mirror/include
    REQUIRES
        app_update
        esp_driver_uart
        esp_driver_usb_serial_jtag
        esp_eth
        esp_event
        esp_http_client
        esp_http_server
        esp_netif
        esp_timer
        esp_websocket_client
        json
        mbedtls
        mqtt
        nvs_flash
        usb
    EMBED_TXTFILES ${CMAKE_SOURCE_DIR}/keys/update-manifest-public-key.pem
)
