# Phase 1: Architecture & Threat/Safety Analysis (`implementation_plan.md`)

**Project:** `customer_projects/automotive/vinfast_ota` (`AUTOMOTIVE`)  
**Owners:** `@Architect` (Primary), `@Safety_Security` (Gatekeeper) | **Reviewers:** `@Automotive`, `@Hardware_Liaison`, `@Validation`, `@DevOps_Mfg`  
**Verification Basis:** `[STATIC REVIEW ONLY]` (architecture, budgets, FMEA/TARA) · `[VERIFIED BY COMMAND]` (traceability & workspace host gate) · `[REQUIRES HARDWARE HIL]` (ESP32-C3 ESP-IDF build, Wi-Fi/TLS, eFuse anti-rollback, brownout)  
**EGM Review Note:** The `egm` plugin is not connected in this session; per `AGENTS.md`, `@Safety_Security` adversarial review is performed directly below without fabricating a fresh-context Goldfish review.

---

## 1. Locked Context & Assumptions

| Parameter | Value | Evidence / Source |
|---|---|---|
| Profile | `AUTOMOTIVE` (strictly isolated from `platform_projects/iot/`) | `docs/customer_kickoff.md`, `AGENTS.md` |
| Product Scope | Unified 2-node PoC: **(A)** `EcuOtaAgent` (Target ECU FBL / UDS Reprogramming Agent) + **(B)** `OtaMaster` (Vehicle OTA Master) + Host Loopback E2E | User selections `A1`–`A4` |
| Target MCU / SoC & SDK | `ESP32-C3` (32-bit single-core RISC-V, up to 160 MHz, 400 KiB SRAM, 384 KiB ROM, 8 KiB RTC SRAM, 4 MiB Flash, Wi-Fi 4, HW Crypto) + `ESP-IDF v5.3/v5.4 LTS` / `FreeRTOS` | User `A3`, ESP32-C3 datasheet (`[REQUIRES HARDWARE HIL]`) |
| Transport | **DoIP only (`ISO 13400-2:2019`, v`0x03` / inv `0xFC`) over Wi-Fi**: UDP `13400` discovery, TCP `13400` (unsecured bench) / TCP `3496` (TLS secured). No physical CAN/CAN-FD bus | User `A1` |
| Language Standard(s) | `C11/C17` vendor-SDK-free HAL headers + `C++17 (-fno-exceptions -fno-rtti)` zero-heap core | User `A3`, `AGENTS.md` |
| Safety / Security Target | `QM` on ESP32-C3 silicon; **ISO 26262 `ASIL-B` ready** (`FTTI: 500 ms`) & **ISO/SAE 21434** aligned (Secure Boot V2, Flash Enc, eFuse anti-rollback, TLS `3496`, UDS `0x27`/`0x29`, Safe Preconditions) | User `A4` |
| Host Test Framework | `Google Test + GMock` (Host Loopback 2-node E2E + fault injection), `ASan/UBSan`, `Valgrind`, `clang-tidy`, `cppcheck` | `scripts/verify_host.sh` |

### Explicit Assumptions

- **ASM-01 (Silicon Qualification Boundary):** `ESP32-C3` is **not** AEC-Q100 qualified and lacks lockstep cores and ECC SRAM/Flash; it operates as a **QM bench PoC** while preserving `ASIL-B`-ready software architecture for portability to `NXP S32K3xx` / `Infineon AURIX TC3xx` / `NXP S32G`.
- **ASM-02 (DoIP-over-Wi-Fi Only):** Physical CAN/CAN-FD transceivers are out of scope for this engagement. `automotive_hal/hal_can.h` remains untouched at platform level and unused by `vinfast_ota` runtime; Wi-Fi topology (`SoftAP` vs router) is `TBD` in `customer_kickoff.md`.
- **ASM-03 (4 MiB Streaming Constraint):** `ESP32-C3` 4 MiB Flash without `factory`/`test` partitions cannot store two 1,792 KiB self-OTA slots *plus* a third 1,792 KiB target firmware image on `OtaMaster`. Therefore, `OtaMaster` **must stream** target firmware in bounded chunks (`<= 1,024 B` payload per `0x36` block, `<= 4 KiB` RAM staging buffer) via `vf_hal_campaign_source_if_t`.
- **ASM-04 (Configurable PoC Routine IDs):** UDS RoutineControl (`0x31`) Routine IDs used in this PoC — `0x0203` (Check Programming Preconditions), `0xFF00` (Erase Inactive Bank), `0xFF01` (Verify SHA-256 + Signature + Anti-Rollback), and `0xFF02` (Commit Pending Slot) — are **project-defined VinFast PoC RIDs** isolated in a configurable header (`vf_uds_config.h`), **not** universal ISO-mandated identifiers.
- **ASM-05 (Zero Hardcoded Secrets & `0x29` Extensibility):** UDS SecurityAccess (`0x27`) uses challenge-response (e.g., HMAC-SHA256 or ECDSA verification over a fresh 16-byte CSPRNG seed via `vf_hal_crypto_if_t`) with keys injected exclusively by the adapter/HSM. Service `0x29` (Authentication) shares the same security gate hook for future PKI certificate rollout.
- **ASM-06 (OTP eFuse Anti-Rollback Policy):** ESP32-C3 eFuse `SECURE_VERSION` anti-rollback storage is one-time programmable (limited bit count, typically 32 bits). It must **never** be bumped during routine debug builds — only on confirmed security-relevant releases after `SafetySupervisor::run_self_test()` succeeds.
- **ASM-07 (Reserved ESP32-C3 Pins):** Strapping pins (`GPIO2`, `GPIO8`, `GPIO9`) and internal SPI flash pins (`GPIO11`–`GPIO17`) remain reserved and untouched by `vinfast_ota` adapters. Exact board revision is `TBD`.
- **ASM-08 (Strict Domain Isolation):** `vinfast_ota` links only `shared/` (`embedded_hal`, `embedded_core`) and `platform_projects/automotive/` (`automotive_hal`). Zero headers or libraries from `platform_projects/iot/` (including `iot_hal/hal_ota.h`) may be included or linked.

---

## 2. Requirements & Traceability Preview

Every requirement maps cleanly from `REQ-xxx` → `ARCH-xxx` → `TEST-xxx` (ASPICE SWE.1–SWE.6).

| REQ-ID | Category | Requirement | Planned Architecture (`ARCH-ID`) | Planned Verification (`TEST-ID`) |
|---|---|---|---|---|
| `REQ-001` | Transport (DoIP) | Implement `ISO 13400-2:2019` (v`0x03`, inv `0xFC`) header validation, Generic Header NACK (`0x0000`), UDP Discovery (`0x0001`/`0x0004`), TCP Routing Activation (`0x0005`/`0x0006` with `0x07` `DeniedRequiresTLS` policy when TLS mandatory), Alive Check (`0x0007`/`0x0008`), and Diagnostic Message (`0x8001`/`0x8002`/`0x8003`). | `ARCH-001` | `TEST-001` |
| `REQ-002` | UDS Session | Implement UDS `0x10` DiagnosticSessionControl (`0x01` Default, `0x02` Programming, `0x03` Extended), `0x3E` TesterPresent (incl. suppressPosRsp bit), and `S3` inactivity timeout (`5,000 ms`) reverting safely to Default Session and re-locking SecurityAccess. | `ARCH-002` | `TEST-002` |
| `REQ-003` | Vehicle Safety | Enforce Vehicle Safe Preconditions (`VehicleSpeed == 0`, `Gear == PARK`, `HV_Drive_Active == false`, `12,000 <= LV_Battery_mV <= 16,000`, telemetry age `<= 500 ms`) before `0x10 0x02`, Erase (`0x31 0xFF00`), Commit (`0x31 0xFF02`), and Reset (`0x11`); reject otherwise with NRC `0x22` (`conditionsNotCorrect`). | `ARCH-002` | `TEST-003` |
| `REQ-004` | Cybersecurity | Implement UDS `0x27` SecurityAccess (fresh 16-byte CSPRNG seed, constant-time verify via `vf_hal_crypto_if_t`, sequence check → NRC `0x24`, lockout after 3 invalid keys → NRC `0x36`, penalty delay `10,000 ms` → NRC `0x37`) plus extensible `0x29` Authentication hook. | `ARCH-003` | `TEST-004` |
| `REQ-005` | UDS Routines | Implement UDS `0x31` RoutineControl for configurable PoC RIDs (`0x0203` Preconditions, `0xFF00` Erase Inactive Bank only, `0xFF01` Verify SHA-256 + Signature + Anti-Rollback, `0xFF02` Commit Pending Slot), gated on Programming Session, unlocked security, and safe preconditions. | `ARCH-004` | `TEST-005` |
| `REQ-006` | UDS Transfer | Implement UDS `0x34` RequestDownload (inactive slot bounds & alignment check, `maxNumberOfBlockLength = 1,026 B`), `0x36` TransferData (strict `blockSequenceCounter` `1..255 -> 0..255`, NRC `0x73` on mismatch, bounded flash writes), and `0x37` RequestTransferExit (exact byte-count check). | `ARCH-004` | `TEST-006` |
| `REQ-007` | Integrity & Anti-Rollback | Validate Signed OTA Manifest (magic, schema version, target ECU ID, payload length), streaming SHA-256 digest, asymmetric signature via `vf_hal_crypto_if_t`, and monotonic anti-rollback (`image.security_version >= chip_min_security_version`) before marking any slot pending. | `ARCH-005` | `TEST-007` |
| `REQ-008` | Dual-Bank A/B | Protect active running bank (`ota_0` or `ota_1`) so it is **never** erased or written in place; mark candidate inactive slot pending atomically only after `0x31 0xFF01` succeeds and `0x31 0xFF02` commits metadata prior to `0x11` HardReset. | `ARCH-005` | `TEST-008` |
| `REQ-009` | Self-Test & Rollback | Integrate `shared/firmware/core` `SafetySupervisor` post-boot: newly flashed bank boots unconfirmed; `confirm_running_slot()` and `commit_security_version()` execute **only** after `SafetySupervisor::run_self_test()` passes. Self-test failure or `boot_attempts > 3` triggers automatic rollback to previous valid bank. | `ARCH-006` | `TEST-009` |
| `REQ-010` | OTA Master FSM | Implement `OtaMaster` deterministic campaign sequence: Discovery → Routing Activation → Precondition Check (`0x31 0x0203`) → `0x10 0x03`/`0x10 0x02` → `0x27` Unlock → `0x31 0xFF00` Erase → `0x34` → streamed `0x36` loop (bounded retries/backoff & NRC `0x78` handling) → `0x37` → `0x31 0xFF01` Verify → `0x31 0xFF02` Commit → `0x11 0x01` Reset → Post-Reset Reconnect & Health Verification. | `ARCH-007` | `TEST-010` |
| `REQ-011` | Streaming Source | Provide bounded streaming `vf_hal_campaign_source_if_t` on `OtaMaster` reading `<= 1,024 B` chunks per `0x36` block with zero dynamic allocation and no requirement for a 3rd 1.7 MiB flash partition on 4 MiB ESP32-C3. | `ARCH-007` | `TEST-011` |
| `REQ-012` | Timing & WDT | Enforce bounded `timeout_ms` on every DoIP send/recv, flash erase/write, crypto verify, and UDS wait (`P2 = 50 ms`, `P2* = 5,000 ms`, `T_TCP_INITIAL_INACTIVITY = 2,000 ms`, `T_TCP_ALIVE_CHECK = 500 ms`, `T_TCP_GENERAL_INACTIVITY = 300,000 ms`) while periodically calling `SafetySupervisor::tick()` (`FTTI = 500 ms`). | `ARCH-006` | `TEST-012` |
| `REQ-013` | Determinism & Isolation | Ensure all C11/C17 HAL headers compile cleanly in C11 & C++17 with `-Wall -Wextra -Wpedantic -Werror -Wconversion -Wsign-conversion -Wshadow`; C++17 core builds with `-fno-exceptions -fno-rtti`, `0` heap allocations (Valgrind clean), GCC `-Wstack-usage=512`, and zero dependency on `platform_projects/iot/`. | `ARCH-008` | `TEST-013` |
| `REQ-014` | E2E & Fault Injection | Deliver 2-node Host Loopback GoogleTest suite (`OtaMaster` ↔ virtual DoIP transport ↔ `EcuOtaAgent` ↔ fake Dual-Bank Flash + `SafetySupervisor`) verifying happy-path OTA plus fault injection: power loss mid-`0x36`, Wi-Fi disconnect/reconnect, corrupted chunk/signature, downgrade version rejection, bad `0x27` key lockout, and vehicle moving (`Speed > 0`) abort. | `ARCH-007` | `TEST-014` |

---

## 3. Decision Log

| ID | Decision | Options Considered | Rationale & Trade-Off |
|---|---|---|---|
| `DEC-01` | Use **DoIP (`ISO 13400-2:2019`) over Wi-Fi** (TCP `13400` bench / TLS `3496` secured) with no physical CAN bus. | TWAI Classic CAN 2.0B (8 B); SPI `MCP2518FD` CAN-FD; DoIP over Wi-Fi. | Locked by customer (`A1`): eliminates extra CAN hardware on ESP32-C3 and supports larger UDS block payloads (`1,024 B`). Trade-off: Wi-Fi latency/jitter and MITM exposure require strict TLS `3496` policy and bounded retries. |
| `DEC-02` | Use **chunk-pull streaming `vf_hal_campaign_source_if_t`** on `OtaMaster`. | Local 1.7 MiB staging partition on Flash; chunk-pull streaming from host/server/external stream. | 4 MiB Flash cannot fit `ota_0` + `ota_1` + full 1.7 MiB target image (`ASM-03`). Streaming keeps RAM `<= 4 KiB` and enables future HTTPS/BLE/SD backend swap without changing `OtaMaster`. |
| `DEC-03` | Define **5 project-scoped C11 HAL contracts** under `firmware/hal/include/vinfast_ota_hal/` and reuse `shared/firmware/hal/`. | Reuse `iot_hal/hal_ota.h`; expand `shared/firmware/hal/`. | Preserves strict `automotive` ↔ `iot` isolation (`ASM-08`) and avoids mutating cross-domain `shared/` headers for automotive-specific DoIP/UDS/vehicle-state concepts. |
| `DEC-04` | Build **unified 2-node C++17 core** (`OtaMaster` + `EcuOtaAgent`) in one project. | Two separate customer repos; sequential Agent-only then Master. | Locked by customer (`A2`): shares DoIP/UDS/Manifest codecs (zero drift) and allows deterministic end-to-end loopback tests on Linux host before touching ESP32-C3 hardware. |
| `DEC-05` | Reuse `embedded::core::SafetySupervisor` from `shared/firmware/core/`. | Write a bespoke boot-health FSM. | Avoids duplicating CRC-32 boot record, monotonic clock checks, WDT supervision, and bounded `max_boot_attempts` rollback logic already verified by 16/16 host tests and Valgrind. |
| `DEC-06` | Implement **UDS `0x27` challenge-response + lockout** and reserve a **`0x29` Authentication hook**; isolate RIDs in `vf_uds_config.h`. | Static key compare; full X.509 `0x29` PKI in Phase 1. | Eliminates hardcoded secret risks while keeping PoC complexity bounded. `0x29` hook enables drop-in certificate authentication for production without breaking core state machines. |
| `DEC-07` | Gate **ESP32-C3 Secure Boot V2, Flash Encryption, and eFuse Anti-Rollback** inside `firmware/adapters/esp32c3_espidf/` (`[REQUIRES HARDWARE HIL]`). | Host-only mock crypto/anti-rollback; burn eFuses unconditionally. | Protects OTP eFuses (`ASM-06`) and allows full host verification without physical chips; production rollout enables ESP-IDF security configs via explicit signed release workflow. |

---

## 4. Component Architecture, State Machines & HAL Boundary

### 4.1 Layered Architecture & Portability Boundary (`ARCH-001`..`ARCH-008`)

```mermaid
flowchart TD
    subgraph App["vinfast_ota Application Core (C++17, -fno-exceptions -fno-rtti, 0 B Heap)"]
        MASTER["OtaMaster Orchestrator (ARCH-007)"]
        AGENT["EcuOtaAgent UDS FBL FSM (ARCH-002..004)"]
        CODECS["Shared Codecs: DoIP ISO 13400-2 (ARCH-001) + UDS ISO 14229 + Manifest/Precond (ARCH-005)"]
        SUP["shared/firmware/core: SafetySupervisor (ARCH-006)"]
    end

    subgraph HAL["C11/C17 Vendor-SDK-Free HAL Boundary (ARCH-008)"]
        VHAL["vinfast_ota_hal/: doip_transport, flash_bank, crypto, vehicle_state, campaign_source"]
        SHAL["shared/firmware/hal/: hal_status, hal_clock, hal_watchdog, hal_nvm"]
    end

    subgraph Adapters["Swappable Platform / Test Adapters"]
        HOST["Host Loopback & GMock Virtual DoIP + Fake Dual-Bank Flash (tests/)"]
        ESP["ESP32-C3 ESP-IDF v5.3/v5.4 LTS + FreeRTOS + lwIP/mbedTLS (firmware/adapters/esp32c3_espidf/)"]
    end

    MASTER --> CODECS
    AGENT --> CODECS
    AGENT --> SUP
    MASTER --> SUP
    CODECS --> VHAL
    MASTER --> VHAL
    AGENT --> VHAL
    SUP --> SHAL
    VHAL -.-> HOST
    SHAL -.-> HOST
    VHAL -.-> ESP
    SHAL -.-> ESP
```

### 4.2 `EcuOtaAgent` State Machine (Target ECU Bootloader / Reprogramming Agent)

```mermaid
stateDiagram-v2
    [*] --> kIdleDefault
    kIdleDefault --> kExtendedSession : "0x10 0x03"
    kExtendedSession --> kProgrammingLocked : "0x10 0x02 (Precond OK)"
    kExtendedSession --> kIdleDefault : "S3 timeout (5000 ms) or 0x10 0x01"
    kProgrammingLocked --> kProgrammingUnlocked : "0x27 Seed/Key OK (or 0x29 OK)"
    kProgrammingLocked --> kProgrammingLocked : "Bad key (NRC 0x35; 3x -> 0x36/0x37)"
    kProgrammingLocked --> kIdleDefault : "S3 timeout or Precond lost (NRC 0x22)"
    kProgrammingUnlocked --> kErasedReady : "0x31 0xFF00 Erase Inactive Bank OK"
    kErasedReady --> kDownloading : "0x34 RequestDownload OK"
    kDownloading --> kDownloading : "0x36 TransferData (seq OK; NRC 0x78 busy)"
    kDownloading --> kTransferComplete : "0x37 RequestTransferExit (size match)"
    kTransferComplete --> kVerifiedPendingCommit : "0x31 0xFF01 SHA-256 + Sig + Anti-Rollback OK"
    kVerifiedPendingCommit --> kResetScheduled : "0x31 0xFF02 Mark Pending OK + 0x11 0x01"
    kResetScheduled --> [*] : "Reboot to unconfirmed slot -> SafetySupervisor self-test"
    kDownloading --> kFaultSafeState : "Flash error / power-loss / seq err abort"
    kTransferComplete --> kFaultSafeState : "Sig / anti-rollback fail (NRC 0x72)"
    kVerifiedPendingCommit --> kFaultSafeState : "Commit NVM fail / Precond lost"
    kFaultSafeState --> kIdleDefault : "Safe reset / active bank retained"
```

### 4.3 `OtaMaster` State Machine (Vehicle OTA Master)

```mermaid
stateDiagram-v2
    [*] --> kIdle
    kIdle --> kDiscovering : "Start campaign (manifest ready)"
    kDiscovering --> kRoutingActivating : "DoIP 0x0004 vehicle announcement"
    kRoutingActivating --> kCheckingPreconditions : "0x0006 Routing Activation OK"
    kCheckingPreconditions --> kAuthenticating : "0x31 0x0203 OK + 0x10 0x03 + 0x10 0x02 OK"
    kAuthenticating --> kErasingTarget : "0x27 Seed/Key OK"
    kErasingTarget --> kRequestingDownload : "0x31 0xFF00 Erase OK (handle 0x78)"
    kRequestingDownload --> kTransferringBlocks : "0x34 OK (maxBlock <= 1026 B)"
    kTransferringBlocks --> kTransferringBlocks : "Stream chunk -> 0x36 (bounded retry)"
    kTransferringBlocks --> kExitingTransfer : "All bytes sent"
    kExitingTransfer --> kVerifyingAndCommitting : "0x37 OK"
    kVerifyingAndCommitting --> kResettingTarget : "0x31 0xFF01 + 0x31 0xFF02 OK"
    kResettingTarget --> kPostBootVerifying : "0x11 0x01 + wait reboot"
    kPostBootVerifying --> kCompleted : "Reconnect + new version confirmed"
    kDiscovering --> kAbortedSafe : "Timeout / max retries"
    kRoutingActivating --> kAbortedSafe : "Denied / 0x07 TLS required"
    kCheckingPreconditions --> kAbortedSafe : "NRC 0x22 Vehicle unsafe"
    kAuthenticating --> kAbortedSafe : "NRC 0x35/0x36/0x37"
    kTransferringBlocks --> kAbortedSafe : "Link drop / flash NRC / timeout"
    kVerifyingAndCommitting --> kAbortedSafe : "Verify or commit failed"
    kPostBootVerifying --> kAbortedSafe : "Rollback detected / unreachable"
```

### 4.4 C11/C17 HAL Contracts (`customer_projects/automotive/vinfast_ota/firmware/hal/include/vinfast_ota_hal/`)

All callbacks take `void* ctx`, enforce explicit non-zero `timeout_ms` for I/O/flash/crypto operations, use fixed-width integer types (`stdint.h`), and return `HAL_NODISCARD hal_status_t` (reusing `shared/firmware/hal/include/hal/hal_status.h`).

| Header | Core Interface Struct | Primary Operations | Timeout / Safety Contract |
|---|---|---|---|
| `vf_hal_doip_transport.h` | `vf_hal_doip_transport_if_t` | `udp_send`, `udp_recv`, `tcp_connect`, `tcp_accept`, `tcp_send`, `tcp_recv`, `tcp_close`, `is_tls_active` | Mandatory `timeout_ms` on every socket call; returns `HAL_ERR_TIMEOUT` / `HAL_ERR_AUTH` on TLS failure; zero dynamic allocation |
| `vf_hal_flash_bank.h` | `vf_hal_flash_bank_if_t` | `get_active_slot`, `get_inactive_slot_info`, `erase_sector`, `write_chunk`, `read_chunk`, `set_pending_slot`, `confirm_running_slot`, `request_rollback`, `get_min_security_version`, `commit_security_version` | **Refuses** erase/write targeting active slot (`HAL_ERR_INVALID_ARG`); sector-level bounded `erase_sector(..., timeout_ms)` prevents WDT starvation |
| `vf_hal_crypto.h` | `vf_hal_crypto_if_t` | `get_random`, `sha256_init`, `sha256_update`, `sha256_final`, `verify_signature`, `compute_security_key`, `constant_time_equal` | Uses hardware TRNG/ECC/RSA/SHA-2 on ESP32-C3; **zero** hardcoded keys or custom cryptography in core |
| `vf_hal_vehicle_state.h` | `vf_hal_vehicle_state_if_t` | `read_snapshot(out_state, timeout_ms)` (`speed_kmh_x10`, `gear`, `hv_drive_active`, `lv_battery_mv`, `sample_timestamp_ms`) | Rejects stale snapshot (`age > 500 ms`) or missing callback; fails closed to unsafe (`NRC 0x22`) |
| `vf_hal_campaign_source.h` | `vf_hal_campaign_source_if_t` | `get_manifest`, `read_chunk(offset, out_buf, req_len, out_len, timeout_ms)` | Bounded chunk reads (`<= 1,024 B`) for 4 MiB streaming on `OtaMaster`; validates `offset + req_len <= image_size` |

### 4.5 ESP32-C3 FreeRTOS / ISR Boundary (`[STATIC REVIEW ONLY]`)

| Execution Context | Owned Components | Blocking / ISR Rules |
|---|---|---|
| Wi-Fi / lwIP System Tasks (ESP-IDF) | Radio MAC, TCP/IP, mbedTLS socket I/O | Owned by ESP-IDF; communicates through bounded socket timeouts (`timeout_ms`) |
| `vinfast_ota_task` (Single deterministic app task, prio TBD) | `SafetySupervisor`, `EcuOtaAgent` *or* `OtaMaster`, DoIP/UDS codecs | Owns watchdog servicing (`SafetySupervisor::tick()`); runs sector-by-sector flash erase/write with NRC `0x78` yield points |
| Hardware ISRs | Timers, UART/USB debug, Wi-Fi driver internal ISRs | **Zero** flash erase/write, **zero** crypto, **zero** unconditional WDT feeding in ISRs |

### 4.6 Portability Answer: *"What changes if we switch MCU family?"*
Moving from **ESP32-C3** (Wi-Fi DoIP PoC) to an automotive MCU/SoC (**NXP S32K3xx / Infineon AURIX TC3xx / NXP S32G** with Automotive Ethernet + HSE/HSM + MCAL Flash) changes **only** `firmware/adapters/<mcu_sdk>/` (and cross-toolchain file). The 5 C11 HAL contracts (`firmware/hal/`), both C++17 state machines + DoIP/UDS/Manifest codecs (`firmware/core/`), `shared/` (`SafetySupervisor`), and the entire Host Loopback GoogleTest suite remain **100% unchanged**.

---

## 5. Memory, Stack, Flash & Timing Budget Estimate `[STATIC REVIEW ONLY]`

### 5.1 ESP32-C3 4 MiB Flash Partition Table (Secure Boot V2, **NO `factory`/`test`**)

| Partition | Type / Subtype | Offset | Size | Purpose / Constraint |
|---|---|---|---|---|
| `bootloader` | ROM-verified 2nd-stage | `0x0000` | `64 KiB` (`0x0000`–`0xFFFF`) | Secure Boot V2 signed bootloader (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`, `CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK`) |
| `partition_table` | Signed table | `0x10000` | `4 KiB` (`0x10000`–`0x10FFF`) | Shifted for Secure Boot V2 digest alignment (exact offsets verified against ESP-IDF v5.x `[REQUIRES HARDWARE HIL]`) |
| `nvs` | `data/nvs` | `0x11000` | `24 KiB` | Non-volatile app config (encrypted via Flash Encryption) |
| `otadata` | `data/ota` | `0x17000` | `8 KiB` | Redundant 2-sector A/B slot state (`ESP_OTA_IMG_NEW`, `PENDING_VERIFY`, `VALID`, `INVALID`) |
| `phy_init` | `data/phy` | `0x19000` | `4 KiB` | RF calibration data (24 KiB alignment pad to `0x20000`) |
| `ota_0` | `app/ota_0` | `0x20000` | `1,792 KiB` (`0x1C0000`) | Bank A application + embedded `EcuOtaAgent` / `OtaMaster` |
| `ota_1` | `app/ota_1` | `0x1E0000` | `1,792 KiB` (`0x1C0000`) | Bank B application (no `factory`/`test` slot per ESP-IDF anti-rollback requirement) |
| `boot_nvm` / `nvs_keys` / reserve | `data/nvs` + keys + reserve | `0x3A0000` | `384 KiB` | `SafetySupervisor` CRC-32 boot-health record, `nvs_keys` (`4 KiB`), future `0x29` cert store & wear-level margin up to `0x400000` |

### 5.2 Core Static RAM, Stack, Flash & Timing Budget

| Module | Static RAM (B) | Worst-Case Stack (B) | Flash `.text/.rodata` (B) | Heap (B) | Timing / Power Impact |
|---|---|---|---|---|---|
| `DoIP Codec` (`ARCH-001`) | `~128` | `<= 256` | `~4,096` | `0` | Header parse `< 5 us` @ 160 MHz |
| `UDS Codec & Session/Precond` (`ARCH-002`) | `~256` | `<= 320` | `~5,120` | `0` | Deterministic O(1) dispatch |
| `SecurityAccess / Auth Hook` (`ARCH-003`) | `~128` | `<= 256` | `~2,048` | `0` | Lockout timer `10,000 ms` |
| `EcuOtaAgent` + TX/RX Buffers (`ARCH-004`/`005`) | `~3,584` (`2 x 1,280 B` + FSM) | `<= 512` | `~10,240` | `0` | Sector erase bounded per call + NRC `0x78` |
| `OtaMaster` + Stream Buffer (`ARCH-007`) | `~2,048` (`1,024 B` chunk + FSM) | `<= 512` | `~8,192` | `0` | Bounded retry backoff on Wi-Fi loss |
| `SafetySupervisor` (`shared`, `ARCH-006`) | `<= 256` (`static_assert`) | `<= 256` | `~3,017` (measured host `.o`) | `0` | `FTTI = 500 ms` watchdog supervision |
| **Core Total (Host-Verified Target)** | **`<= 8,192 B`** (`~2%` of 400 KiB SRAM) | **`<= 512 B/fn`** (`-Wstack-usage=512`) | **`~33 KiB`** (`~1.8%` of 1,792 KiB bank) | **`0 B`** | Target ESP-IDF Wi-Fi/lwIP/mbedTLS RAM/stack `[REQUIRES HARDWARE HIL]` |

*Note on ESP32-C3 target stack:* `vinfast_ota_task` reserves `4,096 B` stack (with mbedTLS/lwIP buffers verified via `uxTaskGetStackHighWaterMark()` on silicon — `[REQUIRES HARDWARE HIL]`).

---

## 6. Failure-Mode, Threat/Safety (FMEA / STRIDE / TARA) & Rollback Analysis

| ID | Domain | Failure Mode / Threat | Standard Alignment | Mitigation | Rollback / Safe Fallback |
|---|---|---|---|---|---|
| `RISK-01` | Security (Spoofing / MITM) | Unauthenticated DoIP UDP discovery / TCP `13400` spoofing or eavesdropping over Wi-Fi | ISO/SAE 21434 (TARA) | Enforce TLS/mTLS on TCP `3496` (`DeniedRequiresTLS` `0x07` on `13400` in secured mode) + UDS `0x27`/`0x29` + signed firmware | Reject unauthenticated session; keep active firmware running |
| `RISK-02` | Security (Tampering) | Malicious or corrupted firmware image injected via `0x36` TransferData | ISO/SAE 21434, Secure Boot | Streaming SHA-256 + asymmetric signature verification (`vf_hal_crypto_if_t`) in `0x31 0xFF01`, plus ROM Secure Boot V2 on boot | Discard inactive slot; NRC `0x72`; never mark pending |
| `RISK-03` | Security (Downgrade) | Attacker replays older legitimately signed image containing known CVEs | ISO/SAE 21434, Anti-Rollback | Reject `image.security_version < chip_min_security_version` in `0x31 0xFF01`; enforce ESP32-C3 eFuse `CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK` | Reject update before commit (`HAL_ERR_ROLLBACK` / NRC `0x72`) |
| `RISK-04` | Safety / Reliability | Power loss or brownout mid-flash erase or mid-`0x36` transfer | ISO 26262, Power-Loss Resilience | Active bank never modified in place; pending bit set only after full verify (`0x31 0xFF02`); enable ESP32-C3 brownout detector | Reboot automatically boots untouched active bank |
| `RISK-05` | Reliability (Comms) | Wi-Fi packet loss / TCP disconnect mid-campaign | ISO 13400-2, ISO 14229-2 | Enforce `P2`/`P2*`/`S3`/`T_TCP_INITIAL_INACTIVITY`/`T_TCP_ALIVE_CHECK`; `OtaMaster` uses bounded retries with backoff | `EcuOtaAgent` reverts to Default Session & re-locks `0x27`; `OtaMaster` enters `kAbortedSafe` |
| `RISK-06` | Safety (Hazard) | OTA flash/reset triggered while vehicle moving or LV battery low | ISO 26262 (ASIL-B Ready) | `vf_hal_vehicle_state_if_t` enforces `Speed == 0`, `Gear == PARK`, `HV_Drive_Active == false`, `12–16 V`, age `<= 500 ms` at `0x10 0x02`, `0x31`, `0x11` | Reject with NRC `0x22`; abort campaign safely without resetting ECU |
| `RISK-07` | Security (Brute Force) | Brute-force guessing of UDS `0x27` SecurityAccess key | ISO/SAE 21434, ISO 14229-1 | 16-byte CSPRNG seed, constant-time compare, sequence enforcement (NRC `0x24`), lockout after 3 invalid keys (NRC `0x36`), `10,000 ms` penalty timer (NRC `0x37`) | Lock remains active until delay expires; zero unlock |
| `RISK-08` | Safety / Availability | Newly flashed valid-signed image crashes or hangs on boot | ISO 26262, Dual-Bank Rollback | New bank boots unconfirmed; `SafetySupervisor::run_self_test()` must succeed before `confirm_running_slot()` / `esp_ota_mark_app_valid_cancel_rollback()` | Auto-rollback to previous valid bank after failure or `max_boot_attempts = 3` |
| `RISK-09` | Safety (Real-Time) | Watchdog reset during long SPI flash erase/write on single-core ESP32-C3 | ISO 26262 (`FTTI = 500 ms`) | Erase sector-by-sector (never monolithic 1.7 MiB blocking erase); send UDS NRC `0x78` (`ResponsePending`) and call `SafetySupervisor::tick()` between bounded operations | Fail-safe timeout abort leaves active bank intact |
| `RISK-10` | Lifecycle / Mfg | Exhaustion of ESP32-C3 OTP eFuse `SECURE_VERSION` bits (limited 32-bit counter) | ESP-IDF Anti-Rollback Guide | Bump `security_version` **only** on security-relevant releases and commit eFuse **only after** self-test passes | Never bump on debug/bench builds; log version bumps in release runbook |

---

## 7. Next Steps & RACI

| Phase | Deliverables | Primary Owner | Reviewer | Gate |
|---|---|---|---|---|
| Phase 1 | `customer_kickoff.md` + `implementation_plan.md` | `@Architect` + `@Safety_Security` | `@Automotive` + `@Hardware_Liaison` + `@Validation` + `@DevOps_Mfg` | **GATE 1** |
| Phase 2 | 5 C11/C17 HAL contracts (`firmware/hal/include/vinfast_ota_hal/*.h`) + `vf_uds_config.h` + strict `-Werror` host C11/C++17 compile check | `@Architect` + `@Firmware` | `@Safety_Security` | **GATE 2** |
| Phase 3 | Core DoIP/UDS/Manifest codecs + `EcuOtaAgent` + `OtaMaster` + ESP32-C3 adapter scaffold (`[REQUIRES HARDWARE HIL]`) + `clang-tidy`/`cppcheck`/deviations | `@Firmware` + `@DevOps_Mfg` | `@Safety_Security` | Internal sign-off |
| Phase 4 | GoogleTest/GMock unit + 2-node Host Loopback E2E + fault-injection suites (`TEST-001`..`TEST-014`) + `bash scripts/verify_host.sh` | `@Validation` + `@DevOps_Mfg` | `@Safety_Security` | Verification proof |
| Phase 5 | `release_walkthrough.md` + `audit_traceability` + RAM/Flash deltas + ESP32-C3 flashing/eFuse/rollback HIL runbook | `@Product_Release` | `@Safety_Security` + User | **GATE 3** |

---

## GATE 1
Reply **`APPROVE`** to lock architecture and begin Phase 2 (Contract-First C11 HAL & Interfaces + strict `-Werror` compile check).
