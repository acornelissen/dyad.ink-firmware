add_executable(DyadinkProgressCacheTest ProgressCacheTest.cpp)

target_include_directories(DyadinkProgressCacheTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(DyadinkProgressCacheTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(DyadinkProgressCacheTest)
