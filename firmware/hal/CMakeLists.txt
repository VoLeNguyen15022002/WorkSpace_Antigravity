add_library(embedded_hal INTERFACE)
target_include_directories(
    embedded_hal
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_compile_features(embedded_hal INTERFACE c_std_11)
