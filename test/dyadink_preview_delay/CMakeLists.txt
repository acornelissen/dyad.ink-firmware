add_executable(DyadinkPreviewDelayTest PreviewDelayTest.cpp)

target_include_directories(DyadinkPreviewDelayTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(DyadinkPreviewDelayTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(DyadinkPreviewDelayTest)
