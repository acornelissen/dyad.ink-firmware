add_executable(DyadinkBookSearchTest BookSearchTest.cpp)
target_include_directories(DyadinkBookSearchTest PRIVATE ../../src)
target_link_libraries(DyadinkBookSearchTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkBookSearchTest)
