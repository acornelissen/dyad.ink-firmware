add_executable(DyadinkCompanionTest CompanionTest.cpp)
target_include_directories(DyadinkCompanionTest PRIVATE ../../src)
target_link_libraries(DyadinkCompanionTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkCompanionTest)
