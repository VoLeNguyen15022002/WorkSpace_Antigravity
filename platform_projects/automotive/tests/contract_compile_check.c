/**
 * @file contract_compile_check.c
 * @brief Strict C11 compile-only verification for automotive_hal contracts.
 */

#include "automotive_hal/hal_can.h"

_Static_assert(HAL_CAN_CLASSIC_MAX_DATA_BYTES == 8U, "Classic CAN payload must be 8 bytes");
_Static_assert(HAL_CAN_MAX_DATA_BYTES == 64U, "CAN-FD max payload must be 64 bytes");
_Static_assert(sizeof(hal_can_frame_t) == 72U, "hal_can_frame_t layout check");

bool automotive_hal_contract_c11_verify(const hal_can_if_t* iface, const hal_can_frame_t* frame);

bool automotive_hal_contract_c11_verify(const hal_can_if_t* iface, const hal_can_frame_t* frame) {
    return hal_can_is_valid(iface) && hal_can_frame_is_valid(frame);
}
