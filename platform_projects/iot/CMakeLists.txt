add_subdirectory(firmware/hal)

add_library(iot_hal_contract_c11_check OBJECT tests/contract_compile_check.c)
set_target_properties(
    iot_hal_contract_c11_check
    PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
)
target_link_libraries(
    iot_hal_contract_c11_check
    PRIVATE
        iot_hal
        embedded_strict_warnings
)
