# Template CMakeLists.txt for IoT customer project: @PROJECT_NAME@
# Copy via scripts/new_customer_project.sh iot <project_name>.

add_library(@PROJECT_NAME@_interface INTERFACE)
target_include_directories(
    @PROJECT_NAME@_interface
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/firmware/hal/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/firmware/core/include"
)
target_link_libraries(
    @PROJECT_NAME@_interface
    INTERFACE
        embedded_hal
        embedded_core
        iot_hal
)
