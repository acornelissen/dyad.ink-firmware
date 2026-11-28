add_executable(DyadinkPressTurnTest PressTurnTest.cpp)
target_include_directories(DyadinkPressTurnTest PRIVATE ../../src)
target_link_libraries(DyadinkPressTurnTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkPressTurnTest)
