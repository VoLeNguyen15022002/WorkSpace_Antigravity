get_filename_component(VF_PROJECT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../../.." ABSOLUTE)
get_filename_component(REPO_ROOT "${VF_PROJECT_DIR}/../../.." ABSOLUTE)

idf_component_register(
    SRCS
        "${REPO_ROOT}/shared/firmware/core/src/safety_supervisor.cpp"
        "${VF_PROJECT_DIR}/firmware/core/src/doip_codec.cpp"
        "${VF_PROJECT_DIR}/firmware/core/src/manifest_codec.cpp"
        "${VF_PROJECT_DIR}/firmware/core/src/ecu_ota_agent.cpp"
        "${VF_PROJECT_DIR}/firmware/core/src/ota_master.cpp"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_doip_framing.c"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_vehicle_state_store.c"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_http_range_helper.c"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_nvs_prov.c"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_shared.c"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_flash.c"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_crypto.c"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_doip.c"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_vehicle_state.c"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_campaign.c"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_hal_init.c"
    INCLUDE_DIRS
        "${REPO_ROOT}/shared/firmware/hal/include"
        "${REPO_ROOT}/shared/firmware/core/include"
        "${VF_PROJECT_DIR}/firmware/hal/include"
        "${VF_PROJECT_DIR}/firmware/core/include"
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/include"
    PRIV_INCLUDE_DIRS
        "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src"
    REQUIRES
        nvs_flash
        app_update
        esp_timer
        esp_partition
        efuse
        esp_http_client
        esp-tls
        lwip
        mbedtls
        freertos
)

set_source_files_properties(
    "${REPO_ROOT}/shared/firmware/core/src/safety_supervisor.cpp"
    "${VF_PROJECT_DIR}/firmware/core/src/doip_codec.cpp"
    "${VF_PROJECT_DIR}/firmware/core/src/manifest_codec.cpp"
    "${VF_PROJECT_DIR}/firmware/core/src/ecu_ota_agent.cpp"
    "${VF_PROJECT_DIR}/firmware/core/src/ota_master.cpp"
    PROPERTIES
        COMPILE_OPTIONS "-std=gnu++17;-fno-exceptions;-fno-rtti;-Wall;-Wextra;-Werror"
)

set_source_files_properties(
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_doip_framing.c"
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_vehicle_state_store.c"
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_http_range_helper.c"
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_nvs_prov.c"
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_shared.c"
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_flash.c"
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_crypto.c"
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_doip.c"
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_vehicle_state.c"
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_campaign.c"
    "${VF_PROJECT_DIR}/firmware/adapters/esp32c3_espidf/src/vf_esp32c3_hal_init.c"
    PROPERTIES
        COMPILE_OPTIONS "-Wall;-Wextra;-Wmissing-prototypes;-Werror"
)
