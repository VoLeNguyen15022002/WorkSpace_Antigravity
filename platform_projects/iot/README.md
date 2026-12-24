# IoT Edge Platform Project (`platform_projects/iot`)

Reusable, MCU-agnostic IoT Edge platform baseline aligned with **ESP-IDF / Zephyr / FreeRTOS**, **MQTT / CoAP / LwM2M**, **TLS/mTLS**, **signed dual-bank A/B OTA with anti-rollback**, **PSA Certified / OWASP IoT**, and **TinyML**.

## Structure

- `docs/` — Power/battery & monthly data budgets, STRIDE/PSA threat models, A/B OTA partition maps.
- `firmware/hal/include/iot_hal/hal_ota.h` — C11/C17 ABI Dual-Bank A/B OTA & anti-rollback contract.
- `firmware/core/` — Reusable IoT core logic (OTA manager, exponential backoff reconnect, TinyML wrapper).
- `firmware/adapters/` — Concrete IoT MCU SDK adapters (e.g., ESP32-S3, STM32U5, nRF9160).
- `tests/` — Strict C11 compile check, GoogleTest/GMock suites, and power-loss / OTA fault harnesses.

## Guardrails

- Never depend on `platform_projects/automotive/`.
- Never commit credentials, private keys, Wi-Fi/broker passwords, or disabled TLS verification flags.
