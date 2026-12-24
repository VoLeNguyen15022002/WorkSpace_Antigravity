add_library(embedded_core_headers INTERFACE)
target_include_directories(
    embedded_core_headers
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(embedded_core_headers INTERFACE embedded_hal)
target_compile_features(embedded_core_headers INTERFACE cxx_std_17)

add_library(embedded_core STATIC src/safety_supervisor.cpp)
set_target_properties(
    embedded_core
    PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
)
target_link_libraries(
    embedded_core
    PUBLIC
        embedded_core_headers
    PRIVATE
        embedded_strict_warnings
)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(embedded_core PRIVATE -Wstack-usage=512)
endif()
