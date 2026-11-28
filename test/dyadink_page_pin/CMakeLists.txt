add_executable(DyadinkPagePinTest PagePinTest.cpp)
target_include_directories(DyadinkPagePinTest PRIVATE ../../src)
target_link_libraries(DyadinkPagePinTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkPagePinTest)
