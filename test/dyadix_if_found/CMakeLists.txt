add_executable(DyadixIfFoundTest IfFoundTest.cpp)
target_include_directories(DyadixIfFoundTest PRIVATE ../../src)
target_link_libraries(DyadixIfFoundTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixIfFoundTest)
