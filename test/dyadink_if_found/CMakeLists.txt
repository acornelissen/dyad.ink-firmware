add_executable(DyadinkIfFoundTest IfFoundTest.cpp)
target_include_directories(DyadinkIfFoundTest PRIVATE ../../src)
target_link_libraries(DyadinkIfFoundTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkIfFoundTest)
