# The header as debug builds compile it, and as every other build does.
add_executable(BuildTimingTest BuildTimingTest.cpp)
target_compile_definitions(BuildTimingTest PRIVATE BUILD_TIMING_ENABLED=1)
target_link_libraries(BuildTimingTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BuildTimingTest)

add_executable(BuildTimingDisabledTest BuildTimingDisabledTest.cpp)
target_link_libraries(BuildTimingDisabledTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BuildTimingDisabledTest)
