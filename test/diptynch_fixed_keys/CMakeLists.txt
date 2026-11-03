add_executable(DiptynchFixedKeysTest FixedKeysTest.cpp)
target_include_directories(DiptynchFixedKeysTest PRIVATE ../../src)
target_link_libraries(DiptynchFixedKeysTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DiptynchFixedKeysTest)
