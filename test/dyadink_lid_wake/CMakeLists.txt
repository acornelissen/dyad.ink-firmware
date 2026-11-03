add_executable(DyadinkLidWakeTest LidWakeTest.cpp)
target_include_directories(DyadinkLidWakeTest PRIVATE ../../lib/hal)
target_link_libraries(DyadinkLidWakeTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkLidWakeTest)
