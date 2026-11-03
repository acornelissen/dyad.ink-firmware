add_executable(DyadixReadingPaceTest ReadingPaceTest.cpp)
target_include_directories(DyadixReadingPaceTest PRIVATE ../../src)
target_link_libraries(DyadixReadingPaceTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixReadingPaceTest)
