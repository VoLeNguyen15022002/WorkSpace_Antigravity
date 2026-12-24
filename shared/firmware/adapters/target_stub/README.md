# Target HAL Adapter Stub (`target_stub`)

Copy this directory to `firmware/adapters/<mcu_sdk>/` when starting a customer
project with a concrete MCU/SoC and SDK (for example `esp32s3_espidf5` or
`s32k344_rtd`).

## Porting Steps

1. Inspect the exact vendor SDK headers and datasheet/TRM present in the
   customer workspace before writing hardware calls.
2. Replace every `TODO(customer-sdk)` stub in `src/target_hal_stub.c`:
   - `hal_clock_if_t`: strictly monotonic millisecond counter (no wall clock).
   - `hal_watchdog_if_t`: bounded hardware watchdog init/kick/safe reset.
   - `hal_nvm_if_t`: atomic, power-loss-safe record storage + A/B slot rollback.
   - `hal_comm_if_t`: bounded-timeout CAN/CAN-FD/UART/MQTT transport adapter.
3. Add a cross-toolchain file at `cmake/toolchains/<mcu_sdk>.cmake` without
   modifying `firmware/hal/include/hal/` or `firmware/core/`.
4. Keep host unit tests running via GMock/fake adapters, and verify target
   execution, watchdog trip, brownout NVM safety, and rollback on physical
   hardware (`[REQUIRES HARDWARE HIL]`).
