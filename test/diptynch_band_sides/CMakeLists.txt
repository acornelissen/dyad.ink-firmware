add_executable(DiptynchBandSidesTest BandSidesTest.cpp)
target_include_directories(DiptynchBandSidesTest PRIVATE ../../src ../../ulp)
target_link_libraries(DiptynchBandSidesTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DiptynchBandSidesTest)
