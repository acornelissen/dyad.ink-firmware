add_executable(DyadixCoverPageTest CoverPageTest.cpp)
target_include_directories(DyadixCoverPageTest PRIVATE ../../src)
target_link_libraries(DyadixCoverPageTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixCoverPageTest)
