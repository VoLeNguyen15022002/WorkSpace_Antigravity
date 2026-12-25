/**
 * @file contract_compile_check.c
 * @brief Strict C11 compile-only verification for vinfast_ota_hal and ESP32-C3 adapter contracts.
 */

#include "esp32c3_espidf/vf_doip_framing.h"
#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "esp32c3_espidf/vf_esp32c3_hal.h"
#include "esp32c3_espidf/vf_http_range_helper.h"
#include "esp32c3_espidf/vf_vehicle_state_store.h"
#include "vinfast_ota_hal/vf_hal_campaign_source.h"
#include "vinfast_ota_hal/vf_hal_crypto.h"
#include "vinfast_ota_hal/vf_hal_doip_transport.h"
#include "vinfast_ota_hal/vf_hal_flash_bank.h"
#include "vinfast_ota_hal/vf_hal_vehicle_state.h"
#include "vinfast_ota_hal/vf_uds_config.h"

_Static_assert(VF_DOIP_HEADER_BYTES == 8U, "DoIP generic header must be 8 bytes");
_Static_assert(VF_DOIP_PROTOCOL_VERSION == 0x03U, "DoIP version must be 0x03 (ISO 13400-2:2019)");
_Static_assert(VF_DOIP_PROTOCOL_VERSION_INV == 0xFCU, "DoIP inverse version must be 0xFC");
_Static_assert(VF_OTA_MANIFEST_SERIALIZED_BYTES == 120U, "Manifest envelope must be 120 bytes");
_Static_assert(VF_UDS_MAX_BLOCK_LENGTH == 1026U, "UDS maxNumberOfBlockLength must be 1026 bytes");
_Static_assert(sizeof(vf_sha256_ctx_t) == 128U, "vf_sha256_ctx_t must be 128 bytes");
_Static_assert(sizeof(vf_flash_slot_t) <= 4U, "vf_flash_slot_t must fit in 32 bits");
_Static_assert(sizeof(vf_gear_position_t) <= 4U, "vf_gear_position_t must fit in 32 bits");
_Static_assert(sizeof(vf_esp32c3_node_role_t) <= 4U, "vf_esp32c3_node_role_t must fit in 32 bits");
_Static_assert(sizeof(vf_esp32c3_wifi_mode_t) <= 4U, "vf_esp32c3_wifi_mode_t must fit in 32 bits");
_Static_assert(VF_ESP32C3_ERASE_BLOCK_PREFERRED_BYTES == 65536U,
               "Preferred ESP32-C3 erase block must be 64 KiB");
_Static_assert(VF_HTTP_STATUS_PARTIAL_CONTENT == 206, "HTTP partial content status must be 206");

bool vinfast_ota_hal_contract_c11_verify(const vf_hal_doip_transport_if_t* doip,
                                         const vf_doip_endpoint_t* ep,
                                         const vf_hal_flash_bank_if_t* flash,
                                         vf_flash_slot_t slot,
                                         const vf_hal_crypto_if_t* crypto,
                                         const vf_hal_vehicle_state_if_t* vstate_if,
                                         const vf_vehicle_state_t* vstate,
                                         const vf_hal_campaign_source_if_t* source,
                                         const vf_ota_manifest_t* manifest,
                                         const uint8_t* lhs,
                                         const uint8_t* rhs,
                                         uint64_t now_ms,
                                         const vf_esp32c3_runtime_config_t* esp_cfg,
                                         const vf_stream_io_t* stream_io,
                                         const vf_esp32c3_hal_full_bundle_t* full_bundle,
                                         vf_esp32c3_node_role_t role);

bool vinfast_ota_hal_contract_c11_verify(const vf_hal_doip_transport_if_t* doip,
                                         const vf_doip_endpoint_t* ep,
                                         const vf_hal_flash_bank_if_t* flash,
                                         vf_flash_slot_t slot,
                                         const vf_hal_crypto_if_t* crypto,
                                         const vf_hal_vehicle_state_if_t* vstate_if,
                                         const vf_vehicle_state_t* vstate,
                                         const vf_hal_campaign_source_if_t* source,
                                         const vf_ota_manifest_t* manifest,
                                         const uint8_t* lhs,
                                         const uint8_t* rhs,
                                         uint64_t now_ms,
                                         const vf_esp32c3_runtime_config_t* esp_cfg,
                                         const vf_stream_io_t* stream_io,
                                         const vf_esp32c3_hal_full_bundle_t* full_bundle,
                                         vf_esp32c3_node_role_t role) {
    const vf_flash_slot_t other = vf_flash_slot_other(slot);
    return vf_hal_doip_is_valid_client(doip) && vf_hal_doip_is_valid_server(doip) &&
           vf_hal_doip_endpoint_is_valid(ep) && vf_hal_flash_bank_is_valid(flash) &&
           vf_flash_slot_is_valid(slot) && vf_flash_slot_is_valid(other) &&
           vf_hal_crypto_is_valid(crypto) &&
           vf_crypto_constant_time_equal(lhs, rhs, VF_CRYPTO_KEY_BYTES) &&
           vf_hal_vehicle_state_is_valid(vstate_if) &&
           vf_vehicle_preconditions_safe(vstate, now_ms) &&
           vf_hal_campaign_source_is_valid(source) && vf_ota_manifest_is_well_formed(manifest) &&
           vf_esp32c3_runtime_config_is_valid(esp_cfg) && vf_stream_io_is_valid(stream_io) &&
           vf_esp32c3_hal_full_bundle_is_valid(full_bundle, role);
}
