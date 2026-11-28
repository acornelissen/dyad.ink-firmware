add_executable(DyadinkHandleKeysTest HandleKeysTest.cpp)
target_include_directories(DyadinkHandleKeysTest PRIVATE ../../src)
target_link_libraries(DyadinkHandleKeysTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkHandleKeysTest)
