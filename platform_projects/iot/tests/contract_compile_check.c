/**
 * @file contract_compile_check.c
 * @brief Strict C11 compile-only verification for iot_hal contracts.
 */

#include "iot_hal/hal_ota.h"

_Static_assert(HAL_OTA_SLOT_A == 0, "HAL_OTA_SLOT_A must be 0");
_Static_assert(HAL_OTA_SLOT_B == 1, "HAL_OTA_SLOT_B must be 1");
_Static_assert(HAL_OTA_MAX_CHUNK_BYTES >= 256U, "OTA chunk size must be practical");
_Static_assert(sizeof(hal_ota_image_meta_t) == 40U, "hal_ota_image_meta_t layout check");

bool iot_hal_contract_c11_verify(const hal_ota_if_t* iface, const hal_ota_image_meta_t* meta);

bool iot_hal_contract_c11_verify(const hal_ota_if_t* iface, const hal_ota_image_meta_t* meta) {
    return hal_ota_is_valid(iface) && hal_ota_meta_is_valid(meta);
}
