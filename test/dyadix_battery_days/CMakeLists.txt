add_executable(DyadixBatteryDaysTest BatteryDaysTest.cpp)
target_include_directories(DyadixBatteryDaysTest PRIVATE ../../src)
target_link_libraries(DyadixBatteryDaysTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixBatteryDaysTest)
