add_executable(DyadinkPaceStoreTest PaceStoreTest.cpp ../../src/dyadink/PaceStore.cpp ../../lib/SafeWrite/SafeWrite.cpp)
target_include_directories(DyadinkPaceStoreTest BEFORE PRIVATE stubs ../../src/dyadink ../../src ../../lib/SafeWrite)
target_link_libraries(DyadinkPaceStoreTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkPaceStoreTest)
