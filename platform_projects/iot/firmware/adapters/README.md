# IoT Target MCU Adapters

Add concrete MCU/RTOS adapters under `firmware/adapters/<mcu_sdk>/` (e.g., `esp32s3_espidf5`, `stm32u5_zephyr`, `nrf9160_ncs`) by implementing `iot_hal` and `shared/firmware/hal` contracts against verified vendor SDK headers.

Never commit hardcoded secrets, private keys, or unverified SDK calls.
