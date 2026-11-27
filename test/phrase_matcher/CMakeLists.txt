add_executable(PhraseMatcherTest
  PhraseMatcherTest.cpp
  ${REPO_ROOT}/lib/Epub/Epub/PhraseMatcher.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)

target_include_directories(PhraseMatcherTest PRIVATE
  ${REPO_ROOT}/test/koreader_xpath_resolver/stubs
  ${REPO_ROOT}/lib/Epub
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/expat
)

target_compile_definitions(PhraseMatcherTest PRIVATE
  XML_CONTEXT_BYTES=0
  XML_GE=0
)

target_link_libraries(PhraseMatcherTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(PhraseMatcherTest)
