add_executable(DyadinkComicSpreadTest ComicSpreadTest.cpp)
target_include_directories(DyadinkComicSpreadTest PRIVATE ../../src)
target_link_libraries(DyadinkComicSpreadTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkComicSpreadTest)
