add_executable(DyadinkCoverFrameTest CoverFrameTest.cpp ../../src/dyadink/CoverFrame.cpp)
target_include_directories(DyadinkCoverFrameTest PRIVATE ../../src)
target_link_libraries(DyadinkCoverFrameTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkCoverFrameTest)
