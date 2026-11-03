add_executable(DyadixCompanionTest CompanionTest.cpp)
target_include_directories(DyadixCompanionTest PRIVATE ../../src)
target_link_libraries(DyadixCompanionTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixCompanionTest)
