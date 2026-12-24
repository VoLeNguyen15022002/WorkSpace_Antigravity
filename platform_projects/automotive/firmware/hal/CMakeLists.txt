add_library(automotive_hal INTERFACE)
target_include_directories(
    automotive_hal
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(automotive_hal INTERFACE embedded_hal)
target_compile_features(automotive_hal INTERFACE c_std_11)
