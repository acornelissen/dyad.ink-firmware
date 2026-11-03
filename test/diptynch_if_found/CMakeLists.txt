add_executable(DiptynchIfFoundTest IfFoundTest.cpp)
target_include_directories(DiptynchIfFoundTest PRIVATE ../../src)
target_link_libraries(DiptynchIfFoundTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DiptynchIfFoundTest)
