add_executable(DyadinkGlossTest GlossTest.cpp CommonWordsTest.cpp)
target_include_directories(DyadinkGlossTest PRIVATE ../../src)
target_link_libraries(DyadinkGlossTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkGlossTest)
target_compile_definitions(DyadinkGlossTest PRIVATE
  COMMON_WORDS_FILE="${REPO_ROOT}/sdcard/dictionaries/common-words.txt")
