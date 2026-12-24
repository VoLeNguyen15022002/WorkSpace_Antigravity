---
name: iot-edge-engineering
description: >-
  Use when working on IoT Edge firmware, ESP-IDF, Zephyr, FreeRTOS,
  MQTT/CoAP/LwM2M, TLS/mTLS, dual-bank A/B OTA with anti-rollback, battery and
  microamp power budgets, TinyML, or projects under platform_projects/iot/ and
  customer_projects/iot/.
---

# IoT Edge Domain Engineering

Apply this skill alongside root `AGENTS.md` and `embedded-orchestrator` when working inside `platform_projects/iot/` or `customer_projects/iot/<project>/`.

## Domain Layout & HAL Contract

- Platform baseline: `platform_projects/iot/`
- Customer engagements: `customer_projects/iot/<project>/` (created via `bash scripts/new_customer_project.sh iot <project_name>`)
- Domain HAL contract: `iot_hal/hal_ota.h` (C11/C17 ABI, dual-bank slots `HAL_OTA_SLOT_A`/`HAL_OTA_SLOT_B`, SHA-256 + anti-rollback `security_version`, bounded chunk writes, `confirm_running()` & `rollback()`).
- Cross-domain core: `shared/firmware/hal/` and `shared/firmware/core/` (`SafetySupervisor`).
- **Strict isolation:** Never include or link anything from `platform_projects/automotive/` or another customer project.

## Role Ownership & Tooling

| Deliverable | Primary Owner | Reviewer | Tooling / Plugins |
|---|---|---|---|
| Power (µA), battery & monthly data budgets | `@IoT_EdgeAI` | `@Hardware_Liaison` | Quantified table in `docs/`; on-demand `chemistry` (gas/environmental sensor analytes) |
| Secure Boot, flash enc, TLS/mTLS, A/B OTA | `@Safety_Security` | `@IoT_EdgeAI` | `egm` (Elephant spec → Goldfish cold review before `GATE 1`), `graphify` (isolation & blast-radius), `superpowers`, `github` |
| Cloud backend, Maps/GPS & companion app | `@IoT_EdgeAI` | `@Safety_Security` | `google-cloud-agy-remote-beta` (Cloud Run, Firestore, Auth, Maps/GPS), `android-cli-plugin` (BLE/Wi-Fi app) |
| Drivers, backoff reconnect, TinyML & R&D | `@Firmware` | `@Validation` | `superpowers`, `egm-review-loop`, `egm-drift-report`, `graphify` (call-graph); on-demand `scientific-literature` (`arxiv`/`dataset-curator`/`paper-processing` for TinyML; `pubmed`/`clinical-trials` for Med-IoT), `science-overview` |
| Regulated Med-IoT / Bio-IoT (when in scope) | `@IoT_EdgeAI` | `@Safety_Security` | On-demand `scientific-literature` (`openfda-database` 510(k)/recalls, `pubmed-database`, `clinical-trials-database`), `genomics` (bio-IoT / point-of-care diagnostics) |
| Fault-injection & power-loss testing | `@Validation` | `@Safety_Security` | GoogleTest/GMock, Valgrind, `pytest`, `github` CI |

## Reliability & Security Checklist

- [ ] Active OTA slot is never overwritten in place; new image stays unconfirmed until self-test passes and auto-rolls back after `max_boot_attempts`.
- [ ] Monotonic anti-rollback `security_version` checked before marking candidate image pending.
- [ ] TLS/mTLS certificate chain and hostname verification enabled; zero hardcoded secrets, Wi-Fi passwords, or private keys in repo.
- [ ] Exponential backoff with jitter on reconnect storms; bounded timeouts on all I/O and NVM writes.
- [ ] `bash scripts/verify_host.sh` passes (`[VERIFIED BY COMMAND]`); physical brownout, RF/EMC, and deep-sleep µA measurements tagged `[REQUIRES HARDWARE HIL]`.
