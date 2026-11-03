add_executable(DyadinkReadingPaceTest ReadingPaceTest.cpp)
target_include_directories(DyadinkReadingPaceTest PRIVATE ../../src)
target_link_libraries(DyadinkReadingPaceTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkReadingPaceTest)
