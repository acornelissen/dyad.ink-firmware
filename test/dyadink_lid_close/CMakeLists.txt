add_executable(DyadinkLidCloseTest LidCloseTest.cpp)
target_include_directories(DyadinkLidCloseTest PRIVATE ../../lib/hal)
target_link_libraries(DyadinkLidCloseTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkLidCloseTest)
