cmake_minimum_required(VERSION 3.16)

# Out-of-tree standalone ESP-IDF v5.4.5 LTS project for VinFast DoIP/UDS OTA PoC (ESP32-C3).
# Zero secrets are stored in this project; runtime credentials/keys live in NVS.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(vinfast_ota_esp32c3)
