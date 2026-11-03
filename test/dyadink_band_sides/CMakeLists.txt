add_executable(DyadinkBandSidesTest BandSidesTest.cpp)
target_include_directories(DyadinkBandSidesTest PRIVATE ../../src ../../ulp)
target_link_libraries(DyadinkBandSidesTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkBandSidesTest)
