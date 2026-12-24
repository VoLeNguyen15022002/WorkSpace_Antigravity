# Automotive Platform Project (`platform_projects/automotive`)

Reusable, MCU-agnostic Automotive platform baseline aligned with **ISO 26262**, **ASPICE SWE.1–SWE.6**, **ISO/SAE 21434**, **MISRA C:2012/2023 & MISRA C++:2023**, **CAN/CAN-FD**, **UDS (ISO 14229)**, and **SOME/IP**.

## Structure

- `docs/` — HARA, FSC/TSC, DBC/ARXML references, diagnostic matrices, and ASPICE traceability.
- `firmware/hal/include/automotive_hal/hal_can.h` — C11/C17 ABI CAN/CAN-FD bounded frame & timeout contract.
- `firmware/core/` — Reusable automotive core logic (UDS dispatcher, DTC/DEM manager, E2E profiles).
- `firmware/adapters/` — Concrete ECU SDK adapters (e.g., NXP S32K3, TriCore TC3xx, RH850, Horizon J6B).
- `tests/` — Strict C11 compile check, GoogleTest/GMock suites, and CAPL/`python-can` HIL harnesses.

## Guardrails

- Never depend on `platform_projects/iot/`.
- Never fabricate register addresses, DIDs, NRCs, or unverified ISO sub-clause IDs.
