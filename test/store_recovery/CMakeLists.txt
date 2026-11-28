add_executable(StoreRecoveryTest StoreRecoveryTest.cpp)

target_include_directories(StoreRecoveryTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(StoreRecoveryTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(StoreRecoveryTest)
