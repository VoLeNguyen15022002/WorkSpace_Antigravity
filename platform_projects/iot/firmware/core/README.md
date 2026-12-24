# IoT Core Modules

Place deterministic, vendor-SDK-free IoT core modules here (for example: A/B OTA state machine, exponential backoff with jitter, telemetry framing, and TinyML arena wrappers).

- Language: C11/C17 or C++17/20 (`-fno-exceptions -fno-rtti`, bounded RAM/Flash).
- Dependencies: `shared/firmware/hal`, `shared/firmware/core`, and `iot_hal` only.
