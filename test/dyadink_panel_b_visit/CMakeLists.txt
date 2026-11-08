add_executable(DyadinkPanelBVisitTest PanelBVisitTest.cpp)

target_include_directories(DyadinkPanelBVisitTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(DyadinkPanelBVisitTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(DyadinkPanelBVisitTest)
