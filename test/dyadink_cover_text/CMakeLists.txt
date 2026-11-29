add_executable(DyadinkCoverTextTest CoverTextTest.cpp)
target_include_directories(DyadinkCoverTextTest PRIVATE ../../src)
target_link_libraries(DyadinkCoverTextTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkCoverTextTest)
