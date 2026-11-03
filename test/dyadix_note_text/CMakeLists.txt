add_executable(DyadixNoteTextTest
  NoteTextTest.cpp
  ${REPO_ROOT}/src/dyadix/NoteText.cpp
  ${REPO_ROOT}/src/util/HtmlToPlainText.cpp
  ${REPO_ROOT}/lib/Epub/Epub/htmlEntities.cpp
)
target_include_directories(DyadixNoteTextTest PRIVATE ../../src ${REPO_ROOT}/src/util ${REPO_ROOT}/lib/Epub)
target_link_libraries(DyadixNoteTextTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadixNoteTextTest)
