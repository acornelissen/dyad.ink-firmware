add_executable(DyadinkLookupPeekTest LookupPeekTest.cpp)
target_include_directories(DyadinkLookupPeekTest PRIVATE ../../src)
target_link_libraries(DyadinkLookupPeekTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkLookupPeekTest)
