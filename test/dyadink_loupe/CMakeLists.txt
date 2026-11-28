add_executable(DyadinkLoupeTest LoupeTest.cpp)
target_include_directories(DyadinkLoupeTest PRIVATE ../../src)
target_link_libraries(DyadinkLoupeTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkLoupeTest)
