add_executable(DiptynchCompanionTest CompanionTest.cpp)
target_include_directories(DiptynchCompanionTest PRIVATE ../../src)
target_link_libraries(DiptynchCompanionTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DiptynchCompanionTest)
