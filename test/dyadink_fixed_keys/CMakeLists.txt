add_executable(DyadinkFixedKeysTest FixedKeysTest.cpp)
target_include_directories(DyadinkFixedKeysTest PRIVATE ../../src)
target_link_libraries(DyadinkFixedKeysTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkFixedKeysTest)
