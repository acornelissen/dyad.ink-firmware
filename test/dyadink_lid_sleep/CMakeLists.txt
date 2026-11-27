add_executable(DyadinkLidSleepTest LidSleepTest.cpp)
target_include_directories(DyadinkLidSleepTest PRIVATE ../../src)
target_link_libraries(DyadinkLidSleepTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkLidSleepTest)
