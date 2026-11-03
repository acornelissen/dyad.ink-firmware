add_executable(DyadixBandSidesTest BandSidesTest.cpp)
target_include_directories(DyadixBandSidesTest PRIVATE ../../src ../../ulp)
target_link_libraries(DyadixBandSidesTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixBandSidesTest)
