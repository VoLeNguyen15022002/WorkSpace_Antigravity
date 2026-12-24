add_library(embedded_target_stub STATIC src/target_hal_stub.c)
set_target_properties(
    embedded_target_stub
    PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
)
target_include_directories(
    embedded_target_stub
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(
    embedded_target_stub
    PUBLIC
        embedded_hal
    PRIVATE
        embedded_strict_warnings
)
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    target_compile_options(embedded_target_stub PRIVATE -Wstack-usage=512)
endif()
