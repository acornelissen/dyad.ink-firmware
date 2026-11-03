add_executable(DyadixLastLineTest LastLineTest.cpp ${REPO_ROOT}/src/dyadix/LastLine.cpp)
target_include_directories(DyadixLastLineTest PRIVATE ../../src)
target_link_libraries(DyadixLastLineTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixLastLineTest)
