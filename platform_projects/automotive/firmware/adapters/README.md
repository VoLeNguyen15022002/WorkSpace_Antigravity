# Automotive Target ECU Adapters

Add concrete MCU/AUTOSAR adapters under `firmware/adapters/<mcu_sdk>/` (e.g., `s32k344_rtd`, `tc397_mcal`, `rh850_f1km`, `j6b_adaptive`) by implementing `automotive_hal` and `shared/firmware/hal` contracts against verified vendor SDK headers.

Never commit fabricated register maps or unverified MCAL signatures.
