add_executable(DyadinkTripleClickTest TripleClickTest.cpp)
target_include_directories(DyadinkTripleClickTest PRIVATE ../../src)
target_link_libraries(DyadinkTripleClickTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkTripleClickTest)
