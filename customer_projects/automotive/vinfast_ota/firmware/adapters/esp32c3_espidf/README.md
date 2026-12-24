# ESP32-C3 ESP-IDF v5.3 / v5.4 LTS Adapter Scaffold (`[REQUIRES HARDWARE HIL]`)

Host-compilable C11 adapter stub for `customer_projects/automotive/vinfast_ota/`.
Outside `#ifdef ESP_PLATFORM`, every callback returns `HAL_ERR_UNSUPPORTED` (and validates NULL pointers with `HAL_ERR_INVALID_ARG`).

## Porting Steps (Target Silicon)

1. Verify installed **ESP-IDF v5.3 / v5.4 LTS** headers before writing hardware calls (Zero-Hallucination rule).
2. Implement each `TODO(esp-idf-v5)` callback inside `src/vf_esp32c3_hal_stub.c`:
   - `vf_hal_doip_transport_if_t`: lwIP UDP (`13400`), TCP (`13400` bench) / mbedTLS TCP (`3496` secured) over Wi-Fi 4.
   - `vf_hal_flash_bank_if_t`: `esp_ota_ops.h` (`ota_0`/`ota_1`, NO `factory`/`test` partition), `esp_partition_erase_range()` sector-by-sector (`4096 B`), `esp_ota_mark_app_valid_cancel_rollback()`, `esp_efuse_update_secure_version()` **only** after post-boot self-test succeeds.
   - `vf_hal_crypto_if_t`: ESP32-C3 TRNG (`esp_fill_random`), SHA-256 (`mbedtls_sha256_*`), ECDSA-P256 signature verification, HSM/NVS-backed `0x27` key derivation (zero hardcoded keys).
   - `vf_hal_vehicle_state_if_t`: telemetry bridge feeding vehicle speed, gear, HV drive status, and 12 V rail (`12000–16000 mV`) with monotonic timestamp.
   - `vf_hal_campaign_source_if_t`: chunk-pull streaming source (`<= 1024 B` per call, e.g., HTTPS/TLS stream or host bridge) to avoid needing a 3rd 1.7 MiB flash slot on 4 MiB Flash.
3. Keep reserved pins untouched:
   - Strapping pins: `GPIO2`, `GPIO8`, `GPIO9`.
   - Internal SPI flash pins: `GPIO11`–`GPIO17`.
4. Verify stack high-water mark (`uxTaskGetStackHighWaterMark()`) on `vinfast_ota_task` (`4096 B` baseline), brownout reset mid-erase/mid-write, and watchdog trip on physical ESP32-C3 hardware (`[REQUIRES HARDWARE HIL]`).
5. **OTP Warning:** Never enable `CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK` eFuse burns on routine debug builds — ESP32-C3 `SECURE_VERSION` eFuse bits are one-time programmable and finite.
