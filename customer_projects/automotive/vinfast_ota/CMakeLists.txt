# CMakeLists.txt for Automotive customer project: vinfast_ota
# Phases 2-4: HAL contracts, deterministic C++17 core, ESP32-C3 stub, and GTest suite.

add_library(vinfast_ota_hal INTERFACE)
target_include_directories(
    vinfast_ota_hal
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/firmware/hal/include"
)
target_link_libraries(
    vinfast_ota_hal
    INTERFACE
        embedded_hal
)

add_library(vinfast_ota_interface INTERFACE)
target_include_directories(
    vinfast_ota_interface
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/firmware/hal/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/firmware/core/include"
)
target_link_libraries(
    vinfast_ota_interface
    INTERFACE
        vinfast_ota_hal
        embedded_core
        automotive_hal
)

add_library(
    vinfast_ota_core
    STATIC
        firmware/core/src/doip_codec.cpp
        firmware/core/src/manifest_codec.cpp
        firmware/core/src/ecu_ota_agent.cpp
        firmware/core/src/ota_master.cpp
)
set_target_properties(
    vinfast_ota_core
    PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
)
target_compile_options(
    vinfast_ota_core
    PRIVATE
        $<$<CXX_COMPILER_ID:GNU>:-Wstack-usage=512>
)
target_link_libraries(
    vinfast_ota_core
    PUBLIC
        vinfast_ota_interface
    PRIVATE
        embedded_strict_warnings
)

add_library(
    vinfast_ota_esp32c3_stub
    STATIC
        firmware/adapters/esp32c3_espidf/src/vf_esp32c3_hal_stub.c
)
set_target_properties(
    vinfast_ota_esp32c3_stub
    PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
)
target_include_directories(
    vinfast_ota_esp32c3_stub
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/firmware/adapters/esp32c3_espidf/include"
)
target_compile_options(
    vinfast_ota_esp32c3_stub
    PRIVATE
        $<$<C_COMPILER_ID:GNU>:-Wstack-usage=512>
)
target_link_libraries(
    vinfast_ota_esp32c3_stub
    PUBLIC
        vinfast_ota_hal
    PRIVATE
        embedded_strict_warnings
)

add_library(
    vinfast_ota_esp32c3_helpers
    STATIC
        firmware/adapters/esp32c3_espidf/src/vf_doip_framing.c
        firmware/adapters/esp32c3_espidf/src/vf_vehicle_state_store.c
        firmware/adapters/esp32c3_espidf/src/vf_http_range_helper.c
)
set_target_properties(
    vinfast_ota_esp32c3_helpers
    PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
)
target_include_directories(
    vinfast_ota_esp32c3_helpers
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/firmware/adapters/esp32c3_espidf/include"
)
target_compile_options(
    vinfast_ota_esp32c3_helpers
    PRIVATE
        $<$<C_COMPILER_ID:GNU>:-Wstack-usage=512>
)
target_link_libraries(
    vinfast_ota_esp32c3_helpers
    PUBLIC
        vinfast_ota_hal
    PRIVATE
        embedded_strict_warnings
)

add_library(vinfast_ota_hal_contract_c11_check OBJECT tests/contract_compile_check.c)
set_target_properties(
    vinfast_ota_hal_contract_c11_check
    PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
)
target_compile_options(
    vinfast_ota_hal_contract_c11_check
    PRIVATE
        $<$<C_COMPILER_ID:GNU>:-Wstack-usage=512>
)
target_include_directories(
    vinfast_ota_hal_contract_c11_check
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/firmware/adapters/esp32c3_espidf/include"
)
target_link_libraries(
    vinfast_ota_hal_contract_c11_check
    PRIVATE
        vinfast_ota_hal
        embedded_strict_warnings
)

add_library(vinfast_ota_core_contract_cpp17_check OBJECT tests/contract_compile_check.cpp)
set_target_properties(
    vinfast_ota_core_contract_cpp17_check
    PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
)
target_compile_options(
    vinfast_ota_core_contract_cpp17_check
    PRIVATE
        $<$<CXX_COMPILER_ID:GNU>:-Wstack-usage=512>
)
target_include_directories(
    vinfast_ota_core_contract_cpp17_check
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/firmware/adapters/esp32c3_espidf/include"
)
target_link_libraries(
    vinfast_ota_core_contract_cpp17_check
    PRIVATE
        vinfast_ota_interface
        embedded_strict_warnings
)

if(EMBEDDED_BUILD_TESTS)
    include(GoogleTest)
    add_executable(test_vinfast_ota tests/test_vinfast_ota.cpp)
    set_target_properties(
        test_vinfast_ota
        PROPERTIES
            CXX_STANDARD 17
            CXX_STANDARD_REQUIRED ON
            CXX_EXTENSIONS OFF
    )
    target_link_libraries(
        test_vinfast_ota
        PRIVATE
            vinfast_ota_core
            vinfast_ota_esp32c3_stub
            GTest::gmock_main
            embedded_test_warnings
    )
    gtest_discover_tests(test_vinfast_ota)

    add_executable(test_esp32c3_helpers tests/test_esp32c3_helpers.cpp)
    set_target_properties(
        test_esp32c3_helpers
        PROPERTIES
            CXX_STANDARD 17
            CXX_STANDARD_REQUIRED ON
            CXX_EXTENSIONS OFF
    )
    target_link_libraries(
        test_esp32c3_helpers
        PRIVATE
            vinfast_ota_esp32c3_helpers
            vinfast_ota_core
            GTest::gmock_main
            embedded_test_warnings
    )
    gtest_discover_tests(test_esp32c3_helpers)
endif()
