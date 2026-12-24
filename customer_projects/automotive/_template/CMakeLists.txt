# Template CMakeLists.txt for Automotive customer project: @PROJECT_NAME@
# Copy via scripts/new_customer_project.sh automotive <project_name>.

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
        automotive_hal
)
