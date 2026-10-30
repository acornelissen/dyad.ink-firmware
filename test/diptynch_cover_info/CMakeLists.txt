add_executable(DiptynchCoverPageTest CoverPageTest.cpp)
target_include_directories(DiptynchCoverPageTest PRIVATE ../../src)
target_link_libraries(DiptynchCoverPageTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DiptynchCoverPageTest)
