# Safety, Security & Coding Compliance Checklists

> **Citation rule:** Reference only standards and topics you have verified directly in workspace documentation or standard texts. Never invent unverified sub-clause numbers, DID values, or NRC tables.

---

## A. Automotive Profile Checklist (ISO 26262 / ASPICE / ISO/SAE 21434 / MISRA)

- [ ] **Requirements & Traceability (ASPICE SWE.1–SWE.6):** Every requirement has a unique `REQ-xxx` ID mapped to `ARCH-xxx`, implementation symbol/file, and executed `TEST-xxx` evidence.
- [ ] **Functional Safety (ISO 26262 Parts 4 & 6):**
  - [ ] Safety Goal, target ASIL (or QM), and Fault Tolerant Time Interval (FTTI) defined by customer.
  - [ ] Any ASIL decomposition includes explicit independence and rationale.
  - [ ] Defensive range checks, monotonic timing supervision, watchdog servicing, and explicit fail-safe state transitions implemented.
  - [ ] Data integrity (CRC/E2E protection) on safety-relevant NVM and bus frames.
- [ ] **Cybersecurity (ISO/SAE 21434):**
  - [ ] Threat Analysis and Risk Assessment (TARA / STRIDE) documented for external interfaces (CAN, Ethernet, OBD/UDS, debug/JTAG, FOTA).
  - [ ] Secure Boot chain verified from immutable root of trust; debug ports locked/authenticated in production.
  - [ ] HSM/crypto hygiene: no hardcoded keys, no custom cryptography, explicit replay/freshness checks (e.g., SecOC where applicable).
  - [ ] UDS (ISO 14229) security access, session preconditions, and NRC priority verified against customer diagnostic spec.
- [ ] **Coding Standards (MISRA C:2012/2023, MISRA C++:2023):**
  - [ ] Explicit fixed-width integer types (`stdint.h` / `<cstdint>`), unsigned bit operations, no implicit narrowing conversions.
  - [ ] No recursion, no unbounded loops, no unchecked pointer dereferences, no VLAs, no dynamic allocation (`malloc`/`new`) in RT/safety paths.
  - [ ] Every unavoidable rule deviation logged using `docs/templates/misra_deviation_template.md`.
- [ ] **Qualification & Hardware:** Temperature grade, AEC-Q100/Q200 component status, and EMC/ESD mitigation reviewed by `@Hardware_Liaison`.

---

## B. IoT Edge Profile Checklist (PSA / OWASP IoT / OTA / Reliability)

- [ ] **Boot & Image Security:**
  - [ ] Verified Secure Boot enabled; unsigned or tampered images rejected prior to execution.
  - [ ] Flash encryption enabled for sensitive partitions (NVS, credentials, telemetry buffers).
  - [ ] Signed OTA images verified with monotonic anti-rollback version counter.
- [ ] **OTA Resilience & Dual-Bank Rollback:**
  - [ ] A/B dual-partition layout ensures the active running image is never overwritten in place.
  - [ ] Newly booted image stays unconfirmed until post-boot self-test and health checks pass.
  - [ ] Unconfirmed boot attempt counter triggers automatic rollback after bounded retries (`max_boot_attempts`).
  - [ ] Power loss mid-download or mid-metadata write leaves a bootable, CRC-validated slot.
- [ ] **Network & Credential Hygiene (OWASP IoT / PSA Certified):**
  - [ ] TLS/mTLS certificate chain and hostname validation enabled (no disabled verification flags in production).
  - [ ] Per-device unique identity provisioned securely (zero hardcoded secrets/shared passwords in repo or firmware).
  - [ ] Exponential backoff with jitter on reconnect storms; bounded request/socket timeouts.
- [ ] **Reliability & Power Budgets:**
  - [ ] Watchdog fed only from healthy monitored tasks (never unconditionally in a timer ISR).
  - [ ] Brownout detector enabled; NVM writes are atomic/wear-leveled with CRC integrity checks.
  - [ ] Stack high-water mark margins, static RAM budget, and average sleep/active µA power budget quantified.
  - [ ] TinyML model arena size, inference latency, and quantization accuracy bounded before integration (if applicable).

---

## C. Static, Dynamic & Host-Verification Gate

- [ ] Strict compilation (`-Wall -Wextra -Wpedantic -Werror -Wconversion -Wsign-conversion -Wshadow`) passes on GCC and Clang.
- [ ] C++ core targets compile cleanly with `-fno-exceptions -fno-rtti` and zero heap allocations in RT/safety paths.
- [ ] `clang-tidy`, `cppcheck`, and `clang-format` check report zero unresolved errors/violations.
- [ ] Google Test unit, boundary, negative, and fault-injection tests pass under ASan/UBSan and `valgrind`.
- [ ] Unavailable target tools (e.g., Helix QAC/QACPP, Trace32, Vector CANoe, physical power/HIL bench) explicitly tagged `[REQUIRES HARDWARE HIL]` / `UNVERIFIED — RUN ON HOST/TARGET`.
