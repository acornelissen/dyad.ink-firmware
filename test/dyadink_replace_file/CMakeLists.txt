add_executable(DyadinkReplaceFileTest ReplaceFileTest.cpp)
target_include_directories(DyadinkReplaceFileTest BEFORE PRIVATE ../dyadink_pace_store/stubs ../../src/dyadink)
target_link_libraries(DyadinkReplaceFileTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkReplaceFileTest)
