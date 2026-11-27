add_executable(DyadinkIdleSleepTest IdleSleepTest.cpp)
target_include_directories(DyadinkIdleSleepTest PRIVATE ../../src)
target_link_libraries(DyadinkIdleSleepTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkIdleSleepTest)
