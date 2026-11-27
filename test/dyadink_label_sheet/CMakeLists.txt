add_executable(DyadinkLabelSheetTest LabelSheetTest.cpp)
target_include_directories(DyadinkLabelSheetTest PRIVATE ../../src)
target_link_libraries(DyadinkLabelSheetTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkLabelSheetTest)
