add_executable(DyadinkLastLineTest LastLineTest.cpp ${REPO_ROOT}/src/dyadink/LastLine.cpp)
target_include_directories(DyadinkLastLineTest PRIVATE ../../src)
target_link_libraries(DyadinkLastLineTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkLastLineTest)
