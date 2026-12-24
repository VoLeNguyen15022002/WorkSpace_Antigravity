# MISRA / Static Analyzer Deviation Record

Use one entry per unavoidable rule or linter deviation. All entries require `@Safety_Security` sign-off before `GATE 3`.

| Field | Entry |
|---|---|
| **Deviation ID** | `DEV-001` |
| **Standard & Rule ID** | `[e.g., MISRA C:2012 Rule X.Y / clang-tidy check-name]` |
| **Severity / Category** | `[Mandatory (cannot deviate) | Required | Advisory]` |
| **File & Line / Symbol** | `[path/to/file.cpp:L123 — function_name]` |
| **Exact Code Scope** | `[Single expression / block / header macro]` |
| **Technical Justification** | `[Why compliant code is infeasible or harms safety/determinism/portability]` |
| **Risk Assessment** | `[Can this cause UB, overflow, out-of-bounds, race, or resource leak?]` |
| **Compensating Controls** | `[Runtime bounds check, static_assert, ASan/UBSan test ID, peer review]` |
| **Regression Test ID** | `[TEST-xxx]` |
| **Expiration / Review Date** | `[Release milestone or date]` |
| **Status & Approvers** | `[Proposed | Approved | Rejected] — @Firmware / @Safety_Security` |
