add_executable(DyadixChargingTest ChargingTest.cpp)
target_include_directories(DyadixChargingTest PRIVATE ../../src ../../ulp)
target_link_libraries(DyadixChargingTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixChargingTest)
