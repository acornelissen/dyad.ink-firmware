add_executable(DyadixComicSpreadTest ComicSpreadTest.cpp)
target_include_directories(DyadixComicSpreadTest PRIVATE ../../src)
target_link_libraries(DyadixComicSpreadTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixComicSpreadTest)
