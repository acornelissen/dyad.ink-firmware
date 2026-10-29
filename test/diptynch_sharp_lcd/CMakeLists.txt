add_executable(DiptynchSharpLcdTest SharpLcdTest.cpp)
target_include_directories(DiptynchSharpLcdTest PRIVATE ../../src)
target_link_libraries(DiptynchSharpLcdTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DiptynchSharpLcdTest)
