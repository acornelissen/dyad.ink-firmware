add_executable(SafeWriteTest SafeWriteTest.cpp ${REPO_ROOT}/lib/SafeWrite/SafeWrite.cpp)
target_include_directories(SafeWriteTest BEFORE PRIVATE stubs ${REPO_ROOT}/lib/SafeWrite)
target_link_libraries(SafeWriteTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(SafeWriteTest)
