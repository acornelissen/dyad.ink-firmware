add_executable(DyadinkReaderMenuGroupsTest ReaderMenuGroupsTest.cpp)

# stub/ first: its I18n.h stands in for the generated keys.
target_include_directories(DyadinkReaderMenuGroupsTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stub
  ${REPO_ROOT}/src
)

target_link_libraries(DyadinkReaderMenuGroupsTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(DyadinkReaderMenuGroupsTest)
