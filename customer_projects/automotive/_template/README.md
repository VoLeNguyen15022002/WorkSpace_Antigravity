# Customer Project: `@PROJECT_NAME@` (`AUTOMOTIVE`)

Generated from `customer_projects/automotive/_template/`.

## Onboarding & Gate Checklist

- [ ] **Step 0 / Kickoff:** Complete `docs/customer_kickoff.md` (MCU/SoC, SDK version, RAM/Flash/stack budgets, ASIL level, MISRA edition, UDS/CAN specs, HIL equipment).
- [ ] **Phase 1 (`GATE 1`):** Write `docs/implementation_plan.md` (run EGM Elephant draft + Goldfish cold review before presenting `GATE 1`).
- [ ] **Phase 2 (`GATE 2`):** Define C11/C17 HAL contracts under `firmware/hal/` and verify clean `-Werror` host compile.
- [ ] **Phases 3–4:** Implement `firmware/core/` + `firmware/adapters/<mcu_sdk>/` + GoogleTest/GMock fault-injection tests under `tests/`; pass `bash scripts/verify_host.sh`.
- [ ] **Phase 5 (`GATE 3`):** Deliver `docs/release_walkthrough.md` with traceability matrix, RAM/Flash/stack proof, and HIL flashing/rollback runbook.

## Dependencies

- Allowed: `shared/`, `platform_projects/automotive/` (`automotive_hal`).
- Forbidden: `platform_projects/iot/`, any sibling directory under `customer_projects/`.
