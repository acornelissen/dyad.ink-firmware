add_executable(DyadixChapterCardTest ChapterCardTest.cpp)
target_include_directories(DyadixChapterCardTest PRIVATE ../../src)
target_link_libraries(DyadixChapterCardTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixChapterCardTest)
