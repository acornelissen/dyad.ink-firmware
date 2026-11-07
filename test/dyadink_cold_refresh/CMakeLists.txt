add_executable(DyadinkColdRefreshTest ColdRefreshTest.cpp)
target_include_directories(DyadinkColdRefreshTest PRIVATE ../../src)
target_link_libraries(DyadinkColdRefreshTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkColdRefreshTest)
