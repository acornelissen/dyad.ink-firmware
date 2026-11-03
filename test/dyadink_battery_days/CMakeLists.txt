add_executable(DyadinkBatteryDaysTest BatteryDaysTest.cpp)
target_include_directories(DyadinkBatteryDaysTest PRIVATE ../../src)
target_link_libraries(DyadinkBatteryDaysTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkBatteryDaysTest)
