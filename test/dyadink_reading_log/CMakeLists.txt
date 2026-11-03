add_executable(DyadinkReadingLogTest ReadingLogTest.cpp)
target_include_directories(DyadinkReadingLogTest PRIVATE ../../src)
target_link_libraries(DyadinkReadingLogTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkReadingLogTest)
