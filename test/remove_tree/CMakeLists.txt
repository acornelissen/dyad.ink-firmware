add_executable(RemoveTreeTest RemoveTreeTest.cpp)

target_include_directories(RemoveTreeTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(RemoveTreeTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(RemoveTreeTest)
