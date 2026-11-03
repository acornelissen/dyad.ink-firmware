add_executable(DyadixSharpLcdTest SharpLcdTest.cpp)
target_include_directories(DyadixSharpLcdTest PRIVATE ../../src)
target_link_libraries(DyadixSharpLcdTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixSharpLcdTest)
