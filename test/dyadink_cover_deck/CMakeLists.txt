add_executable(DyadinkCoverDeckTest CoverDeckTest.cpp)
target_include_directories(DyadinkCoverDeckTest PRIVATE ../../src)
target_link_libraries(DyadinkCoverDeckTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkCoverDeckTest)
