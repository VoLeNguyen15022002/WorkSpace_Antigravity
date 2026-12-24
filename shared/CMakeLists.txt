add_subdirectory(firmware/hal)
add_subdirectory(firmware/core)
add_subdirectory(firmware/adapters/target_stub)

# Contract-only compile verification targets (C11 HAL + C++17 -fno-exceptions -fno-rtti).
add_library(hal_contract_c11_check OBJECT tests/contract_compile_check.c)
set_target_properties(
    hal_contract_c11_check
    PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
)
target_link_libraries(hal_contract_c11_check PRIVATE embedded_hal embedded_strict_warnings)

add_library(core_contract_cpp17_check OBJECT tests/contract_compile_check.cpp)
set_target_properties(
    core_contract_cpp17_check
    PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
)
target_link_libraries(core_contract_cpp17_check PRIVATE embedded_core_headers embedded_strict_warnings)

if(EMBEDDED_BUILD_TESTS)
    add_subdirectory(tests)
endif()
