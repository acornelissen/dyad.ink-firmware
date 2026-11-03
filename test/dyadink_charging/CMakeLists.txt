add_executable(DyadinkChargingTest ChargingTest.cpp)
target_include_directories(DyadinkChargingTest PRIVATE ../../src ../../ulp)
target_link_libraries(DyadinkChargingTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkChargingTest)
