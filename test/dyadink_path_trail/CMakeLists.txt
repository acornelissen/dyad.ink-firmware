add_executable(DyadinkPathTrailTest PathTrailTest.cpp)
target_include_directories(DyadinkPathTrailTest PRIVATE ../../src)
target_link_libraries(DyadinkPathTrailTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkPathTrailTest)
