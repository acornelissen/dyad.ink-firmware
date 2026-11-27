add_executable(DyadinkColophonTest ColophonTest.cpp ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp ${REPO_ROOT}/lib/Utf8/Utf8.cpp)
target_include_directories(DyadinkColophonTest PRIVATE ../../src ../../ulp ${REPO_ROOT}/lib/EpdFont ${REPO_ROOT}/lib/Utf8)
target_link_libraries(DyadinkColophonTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkColophonTest)
# The generated fonts leave a field to its default.
set_source_files_properties(ColophonTest.cpp PROPERTIES COMPILE_OPTIONS -Wno-missing-field-initializers)
