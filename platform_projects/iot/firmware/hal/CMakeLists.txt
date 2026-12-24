add_library(iot_hal INTERFACE)
target_include_directories(
    iot_hal
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(iot_hal INTERFACE embedded_hal)
target_compile_features(iot_hal INTERFACE c_std_11)
