add_executable(DyadixReadingLogTest ReadingLogTest.cpp)
target_include_directories(DyadixReadingLogTest PRIVATE ../../src)
target_link_libraries(DyadixReadingLogTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixReadingLogTest)
