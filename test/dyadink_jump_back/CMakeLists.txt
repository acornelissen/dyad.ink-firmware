add_executable(DyadinkJumpBackTest JumpBackTest.cpp)
target_include_directories(DyadinkJumpBackTest PRIVATE ../../src)
target_link_libraries(DyadinkJumpBackTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkJumpBackTest)
