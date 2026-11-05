add_executable(DyadinkHomePlaceTest HomePlaceTest.cpp ../../src/dyadink/HomePlace.cpp)
target_include_directories(DyadinkHomePlaceTest BEFORE PRIVATE stubs ../../src/dyadink)
target_link_libraries(DyadinkHomePlaceTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkHomePlaceTest)
