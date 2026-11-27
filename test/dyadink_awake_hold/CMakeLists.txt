add_executable(DyadinkAwakeHoldTest AwakeHoldTest.cpp)
target_include_directories(DyadinkAwakeHoldTest PRIVATE ../../src)
target_link_libraries(DyadinkAwakeHoldTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkAwakeHoldTest)
