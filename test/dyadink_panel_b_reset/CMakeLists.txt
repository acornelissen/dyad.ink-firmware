add_executable(DyadinkPanelBResetTest PanelBResetTest.cpp)
target_include_directories(DyadinkPanelBResetTest PRIVATE ../../src)
target_link_libraries(DyadinkPanelBResetTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkPanelBResetTest)
