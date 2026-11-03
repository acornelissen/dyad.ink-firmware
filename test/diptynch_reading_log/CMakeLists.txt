add_executable(DiptynchReadingLogTest ReadingLogTest.cpp)
target_include_directories(DiptynchReadingLogTest PRIVATE ../../src)
target_link_libraries(DiptynchReadingLogTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DiptynchReadingLogTest)
