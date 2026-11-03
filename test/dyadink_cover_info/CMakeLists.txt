add_executable(DyadinkCoverPageTest CoverPageTest.cpp)
target_include_directories(DyadinkCoverPageTest PRIVATE ../../src)
target_link_libraries(DyadinkCoverPageTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkCoverPageTest)
