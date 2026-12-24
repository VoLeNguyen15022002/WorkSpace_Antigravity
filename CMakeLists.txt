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

if(EMBEDDED_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(shared)
add_subdirectory(platform_projects)
add_subdirectory(customer_projects)
