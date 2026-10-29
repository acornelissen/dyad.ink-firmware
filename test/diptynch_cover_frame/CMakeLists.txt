add_executable(DiptynchCoverFrameTest CoverFrameTest.cpp ../../src/diptynch/CoverFrame.cpp)
target_include_directories(DiptynchCoverFrameTest PRIVATE ../../src)
target_link_libraries(DiptynchCoverFrameTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DiptynchCoverFrameTest)
