# Hardware & SDK Stack Presets

Core business logic and HAL interfaces (`shared/firmware/hal/include/hal/*.h`, `platform_projects/{automotive,iot}/firmware/hal/include/`) stay **MCU-agnostic and vendor-SDK-free**. Select or customize a preset only when a customer locks their target hardware and SDK.

---

## Preset Catalog

| Preset | Typical Hardware | OS / Middleware Stack | Protocols & Connectivity | Primary Production Focus |
|---|---|---|---|---|
| **Automotive ECU** | NXP S32K3 / Infineon TriCore TC3xx / Renesas RH850 | Classic AUTOSAR (BSW, MCAL, DCM, DEM, FBL) or FreeRTOS + MCAL | CAN / CAN-FD, LIN, UDS (ISO 14229), SecOC | MISRA C/C++, ISO 26262 (QM/ASIL-A..D), ASPICE SWE.1–SWE.6, AEC-Q100, `-40°C` to `+125°C` |
| **Industrial IoT Node** | STM32U5 / nRF9160 / ESP32-S3 | Zephyr RTOS / FreeRTOS / ESP-IDF | LTE-M, NB-IoT, LoRaWAN, Wi-Fi, BLE, Thread, MQTT, CoAP, LwM2M, TinyML (TFLM / Edge Impulse) | Deep-sleep µA budget, multi-year battery life, TLS/mTLS, signed dual-bank A/B OTA, flash encryption |
| **Gateway / Zonal** | NXP i.MX8 / S32G / Horizon J6B | Linux (Yocto) / QNX + Adaptive AUTOSAR (`ara::com` / `ara::diag`) | Automotive Ethernet TSN, SOME/IP, DoIP, AWS IoT Greengrass / HTTPS | HSM/Secure Boot, FOTA orchestration, MPU/process isolation, fleet observability, mass-scale provisioning |

---

## Customer MCU/SDK Adapter Onboarding Checklist

When a customer provides a specific MCU/SoC and SDK, **do not modify core HAL contracts** unless extending a documented platform-neutral capability:

1. **Inspect exact vendor headers & SDK version** present in the repo/toolchain before writing a single line of adapter code (Zero-Hallucination rule).
2. **Copy `shared/firmware/adapters/target_stub/` into `customer_projects/<domain>/<project>/firmware/adapters/<mcu_sdk>/`** (or `platform_projects/<domain>/firmware/adapters/<mcu_sdk>/` for platform boards) containing:
   - `CMakeLists.txt` (or SDK component manifest such as ESP-IDF `idf_component_register` / Zephyr `zephyr_library`).
   - Implementations of `hal_clock_if_t`, `hal_watchdog_if_t`, `hal_nvm_if_t`, and `hal_comm_if_t`.
   - `README.md` documenting exact SDK version, pin-mux/clock assumptions, interrupt priorities, linker/partition offsets, and hardware verification status.
3. **Add a CMake cross-toolchain file** (`cmake/toolchains/<mcu_sdk>.cmake`) without altering existing `host-*` presets.
4. **Verify host-first parity:** All core tests continue to pass on Linux host with GMock/fake HAL adapters; mark target compilation/flashing `[REQUIRES HARDWARE HIL]` until executed against the real SDK and board.
5. **Confirm resource budgets against linker `.map` output** (`.text`, `.rodata`, `.data`, `.bss`, stack high-water marks, heap = 0 in RT/safety paths, OTA/FEE partition margins).
