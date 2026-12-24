# Automotive Core Modules

Place deterministic, vendor-SDK-free automotive core modules here (for example: UDS service dispatcher, DTC/DEM event debouncer, E2E CRC/sequence-counter protection, and SecOC freshness helpers).

- Language: C11/C17 or C++17/20 (`-fno-exceptions -fno-rtti`, 0 heap in RT/safety paths).
- Dependencies: `shared/firmware/hal`, `shared/firmware/core`, and `automotive_hal` only.
