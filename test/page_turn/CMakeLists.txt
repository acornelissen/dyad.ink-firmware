add_executable(PageTurnTest PageTurnTest.cpp)
target_include_directories(PageTurnTest PRIVATE ../../src)
target_link_libraries(PageTurnTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(PageTurnTest)
