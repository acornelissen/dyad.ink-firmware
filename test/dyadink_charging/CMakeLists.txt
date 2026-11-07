# The charging page draws the clock's digits through ulp/clock_band.c, plain C.
enable_language(C)
add_executable(DyadinkChargingTest ChargingTest.cpp ../../ulp/clock_band.c)
target_include_directories(DyadinkChargingTest PRIVATE ../../src ../../ulp)
target_link_libraries(DyadinkChargingTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkChargingTest)
