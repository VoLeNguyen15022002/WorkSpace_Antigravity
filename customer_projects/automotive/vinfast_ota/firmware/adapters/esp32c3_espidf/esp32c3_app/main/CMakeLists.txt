get_filename_component(VF_PROJECT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../.." ABSOLUTE)

idf_component_register(
    SRCS
        "vf_wifi_mgr.c"
        "vf_console_cmds.c"
        "vf_wokwi_ota_selftest.cpp"
        "app_main.cpp"
    INCLUDE_DIRS
        "."
    PRIV_INCLUDE_DIRS
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src"
    REQUIRES
        vinfast_ota_idf
        esp_wifi
        esp_netif
        esp_event
        console
        nvs_flash
        esp_driver_uart
        esp_driver_usb_serial_jtag
        esp_system
        app_update
        bootloader_support
        mbedtls
        esp_timer
        lwip
        freertos
)

set_source_files_properties(
    "app_main.cpp"
    "vf_wokwi_ota_selftest.cpp"
    PROPERTIES
        COMPILE_OPTIONS "-std=gnu++17;-fno-exceptions;-fno-rtti;-Wall;-Wextra;-Werror"
)

set_source_files_properties(
    "vf_wifi_mgr.c"
    "vf_console_cmds.c"
    PROPERTIES
        COMPILE_OPTIONS "-Wall;-Wextra;-Wmissing-prototypes;-Werror"
)
