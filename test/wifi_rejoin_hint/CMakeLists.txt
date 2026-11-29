add_executable(WifiRejoinHintTest WifiRejoinHintTest.cpp)
target_include_directories(WifiRejoinHintTest PRIVATE ../../src)
target_link_libraries(WifiRejoinHintTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(WifiRejoinHintTest)
