cmake_minimum_required(VERSION 3.22)

project(workspace_antigravity_embedded VERSION 0.1.0 LANGUAGES C CXX)

option(EMBEDDED_BUILD_TESTS "Build GoogleTest unit and fault-injection suites" ON)
option(EMBEDDED_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

add_library(embedded_sanitizer_flags INTERFACE)
if(EMBEDDED_ENABLE_SANITIZERS)
    target_compile_options(
        embedded_sanitizer_flags
        INTERFACE
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
    )
    target_link_options(
        embedded_sanitizer_flags
        INTERFACE
            -fsanitize=address,undefined
    )
endif()

add_library(embedded_strict_warnings INTERFACE)
target_compile_options(
    embedded_strict_warnings
    INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Werror
        -Wconversion
        -Wsign-conversion
        -Wshadow
        -Wdouble-promotion
        -Wformat=2
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
)
target_link_libraries(embedded_strict_warnings INTERFACE embedded_sanitizer_flags)

add_library(embedded_test_warnings INTERFACE)
target_compile_options(
    embedded_test_warnings
    INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Werror
        -Wconversion
        -Wsign-conversion
        -Wshadow
        -Wdouble-promotion
        -Wformat=2
)
target_link_libraries(embedded_test_warnings INTERFACE embedded_sanitizer_flags)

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
    enable_testing()
    add_subdirectory(tests)
endif()
