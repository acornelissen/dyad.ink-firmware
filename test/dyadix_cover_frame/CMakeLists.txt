add_executable(DyadixCoverFrameTest CoverFrameTest.cpp ../../src/dyadix/CoverFrame.cpp)
target_include_directories(DyadixCoverFrameTest PRIVATE ../../src)
target_link_libraries(DyadixCoverFrameTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixCoverFrameTest)
