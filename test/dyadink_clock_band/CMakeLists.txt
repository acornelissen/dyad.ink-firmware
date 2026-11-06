# ulp/clock_band.c is plain C, built as C here as the ULP builds it.
enable_language(C)
add_executable(DyadinkClockBandTest ClockBandTest.cpp CoverDateTest.cpp ../../ulp/clock_band.c)
target_include_directories(DyadinkClockBandTest PRIVATE ../../src ../../ulp)
target_link_libraries(DyadinkClockBandTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkClockBandTest)
