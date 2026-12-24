# Customer Projects

Customer engagements mirror the exact layout of `platform_projects/` under two isolated domains:

- `automotive/<project_name>/` — Automotive customer ECU/gateway engagements.
- `iot/<project_name>/` — IoT Edge customer device/cloud engagements.

Directories prefixed with `_` (such as `_template/`) are scaffolding templates and are automatically skipped by `customer_projects/CMakeLists.txt`.

## Creating a New Customer Project

Run the scaffold script (added in Phase 3) or copy the corresponding `_template/` directory:

```bash
bash scripts/new_customer_project.sh <automotive|iot> <project_name>
```

## Isolation & Security Rules

- Customer projects may depend on `shared/` and their matching domain under `platform_projects/`.
- Customer projects must **never** include source files, docs, or configs from another customer project or from the opposite domain.
- Never commit customer secrets, private keys, Wi-Fi/MQTT credentials, or proprietary binaries.
