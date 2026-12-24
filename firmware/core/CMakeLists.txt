add_library(embedded_core_headers INTERFACE)
target_include_directories(
    embedded_core_headers
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(embedded_core_headers INTERFACE embedded_hal)
target_compile_features(embedded_core_headers INTERFACE cxx_std_17)
