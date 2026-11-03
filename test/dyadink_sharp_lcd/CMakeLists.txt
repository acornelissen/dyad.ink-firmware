add_executable(DyadinkSharpLcdTest SharpLcdTest.cpp)
target_include_directories(DyadinkSharpLcdTest PRIVATE ../../src)
target_link_libraries(DyadinkSharpLcdTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkSharpLcdTest)
