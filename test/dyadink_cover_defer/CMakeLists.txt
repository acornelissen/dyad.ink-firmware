add_executable(DyadinkCoverDeferTest CoverDeferTest.cpp CoverNoBookTest.cpp)

target_include_directories(DyadinkCoverDeferTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(DyadinkCoverDeferTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(DyadinkCoverDeferTest)
