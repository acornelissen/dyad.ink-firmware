add_executable(DyadixJumpBackTest JumpBackTest.cpp)
target_include_directories(DyadixJumpBackTest PRIVATE ../../src)
target_link_libraries(DyadixJumpBackTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixJumpBackTest)
