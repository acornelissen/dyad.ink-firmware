add_executable(DyadinkNoteTextTest
  NoteTextTest.cpp
  ${REPO_ROOT}/src/dyadink/NoteText.cpp
  ${REPO_ROOT}/src/util/HtmlToPlainText.cpp
  ${REPO_ROOT}/lib/Epub/Epub/htmlEntities.cpp
)
target_include_directories(DyadinkNoteTextTest PRIVATE ../../src ${REPO_ROOT}/src/util ${REPO_ROOT}/lib/Epub)
target_link_libraries(DyadinkNoteTextTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkNoteTextTest)
