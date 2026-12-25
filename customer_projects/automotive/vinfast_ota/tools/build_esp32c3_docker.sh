#!/usr/bin/env bash
set -euo pipefail

# Out-of-tree Docker cross-build wrapper for ESP32-C3 (espressif/idf:v5.4.5).
# All generated build artifacts are written strictly under <repo>/build/.
#
# Usage:
#   bash customer_projects/automotive/vinfast_ota/tools/build_esp32c3_docker.sh \
#     <agent|master|wokwi-agent|wokwi-master|prod-check|all>

MODE="${1:-all}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${PROJECT_DIR}/../../.." && pwd)"
APP_REL="customer_projects/automotive/vinfast_ota/firmware/adapters/esp32c3_espidf/esp32c3_app"
IMAGE="${ESP_IDF_IMAGE:-espressif/idf:v5.4.5}"

run_idf_in_docker() {
    local build_name="$1"
    local defaults="$2"
    local extra_role_cfg="$3"
    local action="$4"
    local merged_name="${5:-}"
    local build_dir_rel="build/${build_name}"

    mkdir -p "${REPO_ROOT}/${build_dir_rel}"
    local sdkcfg_file="${REPO_ROOT}/${build_dir_rel}/sdkconfig"
    local role_overlay="${REPO_ROOT}/${build_dir_rel}/sdkconfig.role"

    printf '%b\n' "${extra_role_cfg}" > "${role_overlay}"
    local sdk_defaults="${defaults};/work/${build_dir_rel}/sdkconfig.role"

    echo "=== [${build_name}] action=${action} image=${IMAGE} ==="
    docker run --rm \
        -u "$(id -u):$(id -g)" \
        -e HOME=/tmp \
        -v "${REPO_ROOT}:/work" \
        -w "/work/${APP_REL}" \
        "${IMAGE}" \
        bash -c "set -euo pipefail; \
            . /opt/esp/idf/export.sh >/dev/null 2>&1; \
            idf.py -B '/work/${build_dir_rel}' \
                -DSDKCONFIG='/work/${build_dir_rel}/sdkconfig' \
                -DSDKCONFIG_DEFAULTS='${sdk_defaults}' \
                -DIDF_TARGET=esp32c3 \
                ${action}; \
            if [ '${action}' = 'build' ]; then \
                idf.py -B '/work/${build_dir_rel}' -DSDKCONFIG='/work/${build_dir_rel}/sdkconfig' size; \
                if [ -n '${merged_name}' ]; then \
                    (cd '/work/${build_dir_rel}' && python3 -m esptool --chip esp32c3 merge_bin -o '${merged_name}' @flash_args); \
                fi; \
            fi"
    test -f "${sdkcfg_file}"
}

build_one() {
    local def_base="/work/${APP_REL}/sdkconfig.defaults"
    local def_wokwi="${def_base};/work/${APP_REL}/sdkconfig.wokwi"
    local def_prod="${def_base};/work/${APP_REL}/sdkconfig.prod"
    case "$1" in
        agent)
            run_idf_in_docker "esp32c3-agent" "${def_base}" \
                "CONFIG_VF_OTA_ROLE_AGENT=y\n# CONFIG_VF_OTA_ROLE_MASTER is not set" \
                "build" "merged-agent.bin"
            ;;
        master)
            run_idf_in_docker "esp32c3-master" "${def_base}" \
                "# CONFIG_VF_OTA_ROLE_AGENT is not set\nCONFIG_VF_OTA_ROLE_MASTER=y" \
                "build" "merged-master.bin"
            ;;
        wokwi-agent)
            run_idf_in_docker "esp32c3-wokwi-agent" "${def_wokwi}" \
                "CONFIG_VF_OTA_ROLE_AGENT=y\n# CONFIG_VF_OTA_ROLE_MASTER is not set" \
                "build" "merged-wokwi-agent.bin"
            ;;
        wokwi-master)
            run_idf_in_docker "esp32c3-wokwi-master" "${def_wokwi}" \
                "# CONFIG_VF_OTA_ROLE_AGENT is not set\nCONFIG_VF_OTA_ROLE_MASTER=y" \
                "build" "merged-wokwi-master.bin"
            ;;
        prod-check)
            run_idf_in_docker "esp32c3-prod-check" "${def_prod}" \
                "CONFIG_VF_OTA_ROLE_AGENT=y\n# CONFIG_VF_OTA_ROLE_MASTER is not set" \
                "reconfigure" ""
            ;;
        *)
            echo "ERROR: unknown build mode '$1'" >&2
            exit 2
            ;;
    esac
}

if [ "${MODE}" = "all" ]; then
    build_one agent
    build_one master
    build_one wokwi-agent
    build_one wokwi-master
    build_one prod-check
else
    build_one "${MODE}"
fi
