# Platform Projects

Contains reusable, MCU-agnostic platform foundations organized into **two strictly isolated domains**:

- [`automotive/`](./automotive/README.md) — ISO 26262, ASPICE SWE.1–SWE.6, ISO/SAE 21434, MISRA C/C++, CAN/CAN-FD, UDS (ISO 14229), SOME/IP.
- [`iot/`](./iot/README.md) — ESP-IDF/Zephyr/FreeRTOS, MQTT/CoAP/LwM2M, TLS/mTLS, Dual-Bank A/B OTA with anti-rollback, PSA/OWASP IoT, TinyML.

## Canonical Project Layout

Every domain in `platform_projects/` and every engagement in `customer_projects/` follows the same structure:

```text
<domain_or_customer>/
├── CMakeLists.txt
├── README.md
├── docs/
├── firmware/
│   ├── hal/        # C11/C17 ABI contracts (vendor-SDK-free)
│   ├── core/       # Deterministic domain logic
│   └── adapters/   # Target MCU/SDK ports
└── tests/          # Host compile checks, unit & fault-injection suites
```

## Isolation Rule

- `automotive/` and `iot/` may depend on `shared/`, **never** on each other.
- Cross-domain code belongs in `shared/` only after review by `@Architect` and `@Safety_Security`.
