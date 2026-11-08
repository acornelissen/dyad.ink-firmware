add_executable(DyadinkOpenBookRowsTest OpenBookRowsTest.cpp)

target_include_directories(DyadinkOpenBookRowsTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(DyadinkOpenBookRowsTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(DyadinkOpenBookRowsTest)
