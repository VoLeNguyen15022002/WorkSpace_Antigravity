# Phase 5: Release & Verification Walkthrough (`release_walkthrough.md`)

**Owner:** `@Product_Release` | **Reviewers:** `@Safety_Security`, `@Validation`, `@DevOps_Mfg`

---

## 1. Change Summary & Modified Files

| Path | Role | Summary |
|---|---|---|
| | | |

## 2. Requirement-to-Test Traceability Matrix

| REQ-ID | Implementation (File / Symbol) | Test Case (`TEST-ID` / GTest Name) | Evidence Tag | Status |
|---|---|---|---|---|
| `REQ-001` | | | `[VERIFIED BY COMMAND]` | PASS / UNVERIFIED |

## 3. Static Analysis, Sanitizer & Host Test Proof `[VERIFIED BY COMMAND]`

- **Build command & result:** `[paste exact command and exit status]`
- **Unit & fault-injection tests:** `[passed / failed / skipped]`
- **Sanitizers & memory check (ASan/UBSan/Valgrind):** `[summary]`
- **Static analyzers (`clang-tidy`, `cppcheck`, `clang-format`, QAC):** `[summary]`
- **MISRA / linter deviations:** `[link to filled misra_deviation_template.md or "None"]`

## 4. RAM, Flash & Stack Delta Impact

| Target / Artifact | `.text` (B) | `.rodata` (B) | `.data` (B) | `.bss` (B) | Max Stack (B) | Heap (B) | Evidence Tag |
|---|---|---|---|---|---|---|---|
| Host object / ELF | | | | | | `0` | `[VERIFIED BY COMMAND]` |
| Target MCU `.map` | TBD | TBD | TBD | TBD | TBD | `0` | `[REQUIRES HARDWARE HIL]` |

## 5. Open Risks & Deferred Items

| ID | Risk / Gap | Impact | Owner | Target Resolution |
|---|---|---|---|---|
| | | | | |

## 6. Target Hardware Verification, Flashing & Rollback Runbook `[REQUIRES HARDWARE HIL]`

1. **Cross-build:** Exact SDK/toolchain version, build command, expected binary SHA-256 checksum.
2. **Secure provisioning & flashing:** Bootloader + A/B partition offsets, Secure Boot/debug-lock checklist, flashing tool sequence.
3. **Smoke & HIL verification:** Watchdog timeout trip test, brownout/power-loss NVM write test, OTA confirm/rollback test, bus/cloud protocol test.
4. **Rollback procedure:** Step-by-step revert to last-known-good signed image and verification checks.

---

## GATE 3
Reply **`APPROVE`** to authorize tagging, merging the pull request, or running flashing scripts.
