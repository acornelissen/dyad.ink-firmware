add_executable(DyadixFixedKeysTest FixedKeysTest.cpp)
target_include_directories(DyadixFixedKeysTest PRIVATE ../../src)
target_link_libraries(DyadixFixedKeysTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixFixedKeysTest)
