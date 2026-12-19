find_package(GTest REQUIRED)

add_executable(a2droid_tests
    test_core.cpp
    test_capabilities.cpp
    test_process.cpp
    test_runtime.cpp
    test_phase2.cpp
    test_v2.cpp
)

target_link_libraries(a2droid_tests PRIVATE
    a2droid_core
    a2droid_warnings
    GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(a2droid_tests)
