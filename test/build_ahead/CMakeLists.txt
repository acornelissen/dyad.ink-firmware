add_executable(BuildAheadTest BuildAheadTest.cpp)
target_include_directories(BuildAheadTest PRIVATE ../../src)
target_link_libraries(BuildAheadTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BuildAheadTest)
