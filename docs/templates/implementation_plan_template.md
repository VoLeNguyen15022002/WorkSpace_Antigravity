# Phase 1: Architecture & Threat/Safety Analysis (`implementation_plan.md`)

**Owners:** `@Architect` (Primary), `@Safety_Security` (Gatekeeper) | **Reviewers:** `@Validation`, `@DevOps_Mfg`  
**Verification Basis:** `[VERIFIED BY COMMAND]` / `[STATIC REVIEW ONLY]` / `[REQUIRES HARDWARE HIL]`

---

## 1. Locked Context & Assumptions

| Parameter | Value | Evidence / Source |
|---|---|---|
| Profile | `[AUTOMOTIVE | IOT | HYBRID]` | |
| Target MCU / SoC & SDK | | |
| Language Standard(s) | | |
| Safety / Security Target | | |
| Host Test Framework | | |

- **ASM-01:** ...

## 2. Requirements & Traceability Preview

| REQ-ID | Category | Requirement | Planned Architecture (`ARCH-ID`) | Planned Verification (`TEST-ID`) |
|---|---|---|---|---|
| `REQ-001` | | | `ARCH-001` | `TEST-001` |

## 3. Decision Log

| ID | Decision | Options Considered | Rationale & Trade-Off |
|---|---|---|---|
| `DEC-01` | | | |

## 4. Component Architecture, State Machine & HAL Boundary

- Insert Mermaid `flowchart` showing layers and portability boundary (`shared/firmware/core` & `platform_projects/<domain>` -> `hal` <- `adapters`).
- Insert Mermaid `stateDiagram-v2` showing states, transitions, timeouts, and fail-safe state.
- Document every C11/C17 HAL interface contract, timeout parameter, and error code.
- Answer: *"What changes if we switch MCU family?"*

## 5. Memory, Stack, Flash & Power Budget Estimate `[STATIC REVIEW ONLY]`

| Module | Static RAM (B) | Worst-Case Stack (B) | Flash `.text/.rodata` (B) | Heap (B) | Power / Timing Impact |
|---|---|---|---|---|---|
| | | | | `0` (RT/safety) | |

## 6. Failure-Mode, Threat/Safety (FMEA/STRIDE) & Rollback Analysis

| ID | Domain | Failure Mode / Threat | Standard Alignment | Mitigation | Rollback / Safe Fallback |
|---|---|---|---|---|---|
| `RISK-01` | | | | | |

## 7. Next Steps & RACI

| Phase | Deliverables | Primary Owner | Reviewer | Gate |
|---|---|---|---|---|
| Phase 1 | `implementation_plan.md` | `@Architect` + `@Safety_Security` | `@Validation` + `@DevOps_Mfg` | **GATE 1** |
| Phase 2 | HAL & interface contracts + strict compile check | `@Architect` + `@Firmware` | `@Safety_Security` | **GATE 2** |
| Phase 3 | Implementation + static review + deviations | `@Firmware` + `@DevOps_Mfg` | `@Safety_Security` | Internal sign-off |
| Phase 4 | Unit + fault-injection + sanitizers + analyzer logs | `@Validation` + `@DevOps_Mfg` | `@Safety_Security` | Verification proof |
| Phase 5 | `release_walkthrough.md` + HIL/rollback runbook | `@Product_Release` | `@Safety_Security` + User | **GATE 3** |

---

## GATE 1
Reply **`APPROVE`** to lock architecture and begin interface/code implementation.
