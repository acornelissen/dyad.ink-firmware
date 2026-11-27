add_executable(VisibleTextScannerTest
  VisibleTextScannerTest.cpp
  ${REPO_ROOT}/lib/Epub/Epub/VisibleTextScanner.cpp
  ${REPO_ROOT}/lib/Epub/Epub/PhraseMatcher.cpp
  ${REPO_ROOT}/lib/Epub/Epub/htmlEntities.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/expat/xmlparse.c
  ${REPO_ROOT}/lib/expat/xmlrole.c
  ${REPO_ROOT}/lib/expat/xmltok.c
)

target_include_directories(VisibleTextScannerTest PRIVATE
  ${REPO_ROOT}/test/koreader_xpath_resolver/stubs
  ${REPO_ROOT}/lib/Epub
  ${REPO_ROOT}/lib/Epub/Epub
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/XmlParserUtils
  ${REPO_ROOT}/lib/expat
)

target_compile_definitions(VisibleTextScannerTest PRIVATE
  XML_CONTEXT_BYTES=0
  XML_GE=0
)

target_link_libraries(VisibleTextScannerTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(VisibleTextScannerTest)
