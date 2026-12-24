include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

add_executable(test_safety_supervisor test_safety_supervisor.cpp)
set_target_properties(
    test_safety_supervisor
    PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
)
target_include_directories(test_safety_supervisor PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(
    test_safety_supervisor
    PRIVATE
        embedded_core
        embedded_target_stub
        GTest::gmock_main
        embedded_test_warnings
)

gtest_discover_tests(test_safety_supervisor)
