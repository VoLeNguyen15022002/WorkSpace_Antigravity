/**
 * @file hal_nvm.h
 * @brief Integrity-checked non-volatile memory and rollback HAL contract.
 *
 * Abstracts automotive FEE/FBL boot records and IoT NVS/LittleFS dual-bank
 * A/B OTA rollback hooks without vendor SDK coupling.
 */

#ifndef EMBEDDED_HAL_NVM_H_
#define EMBEDDED_HAL_NVM_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum supported NVM record payload size in bytes. */
#define HAL_NVM_MAX_RECORD_BYTES (256U)

/** @brief Reserved record ID storing the boot-health / rollback envelope. */
#define HAL_NVM_BOOT_HEALTH_RECORD_ID (0x0001U)

/**
 * @brief Reads a record from non-volatile memory into a caller-provided buffer.
 * @param ctx Adapter-owned context pointer.
 * @param record_id Logical record identifier.
 * @param out_buf Destination buffer (must be non-NULL).
 * @param buf_cap Destination buffer capacity in bytes.
 * @param out_len Receives exact number of bytes read on success.
 * @return HAL_OK on success or an explicit error code.
 */
typedef hal_status_t (*hal_nvm_read_fn)(void* ctx,
                                                      uint16_t record_id,
                                                      uint8_t* out_buf,
                                                      size_t buf_cap,
                                                      size_t* out_len);

/**
 * @brief Writes a bounded record to non-volatile memory within a timeout.
 * @param ctx Adapter-owned context pointer.
 * @param record_id Logical record identifier.
 * @param data Source buffer (must be non-NULL).
 * @param data_len Source length in bytes (<= HAL_NVM_MAX_RECORD_BYTES).
 * @param timeout_ms Mandatory maximum write timeout in milliseconds (> 0).
 * @return HAL_OK on success or an explicit error code.
 */
typedef hal_status_t (*hal_nvm_write_fn)(void* ctx,
                                                       uint16_t record_id,
                                                       const uint8_t* data,
                                                       size_t data_len,
                                                       uint32_t timeout_ms);

/**
 * @brief Flags the active boot slot invalid and requests atomic A/B rollback.
 * @param ctx Adapter-owned context pointer.
 * @return HAL_OK when rollback request is durably recorded.
 */
typedef hal_status_t (*hal_nvm_request_rollback_fn)(void* ctx);

/**
 * @brief NVM & rollback HAL virtual table.
 */
typedef struct hal_nvm_if_s {
    void* ctx;
    hal_nvm_read_fn read_record;
    hal_nvm_write_fn write_record;
    hal_nvm_request_rollback_fn request_rollback;
} hal_nvm_if_t;

/**
 * @brief Validates that an NVM HAL descriptor contains all required callbacks.
 * @param iface NVM interface pointer to validate.
 * @return true when iface and all mandatory callbacks are non-NULL.
 */
static inline bool hal_nvm_is_valid(const hal_nvm_if_t* iface) {
    return (iface != NULL) && (iface->read_record != NULL) && (iface->write_record != NULL) &&
           (iface->request_rollback != NULL);
}

#ifdef __cplusplus
}
#endif

#endif /* EMBEDDED_HAL_NVM_H_ */
