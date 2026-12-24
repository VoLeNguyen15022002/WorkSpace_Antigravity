# Customer Project: `@PROJECT_NAME@` (`IOT`)

Generated from `customer_projects/iot/_template/`.

## Onboarding & Gate Checklist

- [ ] **Step 0 / Kickoff:** Complete `docs/customer_kickoff.md` (MCU/SoC, SDK/RTOS version, RAM/Flash/stack budgets, sleep µA & battery life, TLS/mTLS, Secure Boot, A/B OTA, TinyML).
- [ ] **Phase 1 (`GATE 1`):** Write `docs/implementation_plan.md` (run EGM Elephant draft + Goldfish cold review before presenting `GATE 1`).
- [ ] **Phase 2 (`GATE 2`):** Define C11/C17 HAL contracts under `firmware/hal/` and verify clean `-Werror` host compile.
- [ ] **Phases 3–4:** Implement `firmware/core/` + `firmware/adapters/<mcu_sdk>/` + GoogleTest/GMock fault-injection/power-loss tests under `tests/`; pass `bash scripts/verify_host.sh`.
- [ ] **Phase 5 (`GATE 3`):** Deliver `docs/release_walkthrough.md` with traceability matrix, data/power/RAM/Flash proof, and OTA rollback runbook.

## Dependencies

- Allowed: `shared/`, `platform_projects/iot/` (`iot_hal`).
- Forbidden: `platform_projects/automotive/`, any sibling directory under `customer_projects/`.
