add_executable(DyadinkChapterCardTest ChapterCardTest.cpp)
target_include_directories(DyadinkChapterCardTest PRIVATE ../../src)
target_link_libraries(DyadinkChapterCardTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkChapterCardTest)
