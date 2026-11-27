add_executable(DyadinkNoCardTest NoCardTest.cpp)
target_include_directories(DyadinkNoCardTest PRIVATE ../../src)
target_link_libraries(DyadinkNoCardTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkNoCardTest)
