# Ready-to-Use Embedded AI Team Task Prompts

Copy a brief below after completing `docs/templates/customer_kickoff_template.md`. Adjust MCU/SDK and numeric targets to match the customer specification.

---

## Task 01 — New ECU Bring-Up
- **Primary Owner:** `@Architect` + `@Firmware` | **Reviewer:** `@Validation`
- **Brief:**
  > "We have a new `<MCU_EVK>` board. Create a 2-week bring-up plan covering clock tree configuration, MCAL/HAL porting, blinky + UART console, current/power measurement, and HIL readiness checklist. Output: sprint plan, pin/clock assumptions (`@Hardware_Liaison`), RACI, and risk register."

## Task 02 — Low-Power IoT Optimization
- **Primary Owner:** `@IoT_EdgeAI` + `@Firmware` | **Reviewer:** `@Hardware_Liaison`
- **Brief:**
  > "Our sensor node drains its `<BATTERY_mAh>` battery in `<ACTUAL_MONTHS>` vs. target `<TARGET_YEARS>`. Audit sleep modes, wake sources, sensor polling cadence, radio TX power, and MQTT/CoAP keep-alive intervals. Propose firmware + hardware fixes with a quantified µA and monthly data budget table."

## Task 03 — ISO 26262 Work Product
- **Primary Owner:** `@Automotive` + `@Safety_Security` | **Reviewer:** `@Architect`
- **Brief:**
  > "Draft HARA and Functional Safety Concept for `<PRODUCT>` targeting `<ASIL_LEVEL>`. Include safety goals, Fault Tolerant Time Interval (FTTI), safe state definitions, ASIL decomposition rationale (if used), and verification methods. Cite only verified ISO 26262 references and mark any unverified sub-clause for customer assessor confirmation."

## Task 04 — OTA & Secure Boot Design
- **Primary Owner:** `@Safety_Security` + `@DevOps_Mfg` | **Reviewer:** `@IoT_EdgeAI` + `@Firmware`
- **Brief:**
  > "Design signed dual-bank A/B OTA with automatic rollback, monotonic anti-rollback counter, SecOC/TLS verification, and HSM/secure key provisioning for `<VOLUME>` units. Include state machine (Mermaid), power-loss fault matrix, STRIDE threat model, and factory provisioning flow."

## Task 05 — Host & HIL Test Automation
- **Primary Owner:** `@Validation` + `@Firmware` | **Reviewer:** `@Safety_Security`
- **Brief:**
  > "Generate host Google Test + GMock fault-injection tests and HIL test scripts (Vector CANoe CAPL / `python-can` / MQTT harness) for `<FEATURE / UDS SERVICES>`. Include pass/fail criteria, timeout/NRC priority cases, coverage goals, and CI integration steps."
