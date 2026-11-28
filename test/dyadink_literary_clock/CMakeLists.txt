enable_language(C)
# The test includes LiteraryClockDraw.h, so PreviewDraw.h: it needs zlib.h.
find_package(ZLIB REQUIRED)
add_executable(DyadinkLiteraryClockTest
  LiteraryClockTest.cpp
  LiteraryClockTypeTest.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/InflateReader/InflateReader.cpp
  ${REPO_ROOT}/lib/uzlib/src/tinflate.c
)
target_include_directories(DyadinkLiteraryClockTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../dyadink_preview
  ${REPO_ROOT}/src
  ${REPO_ROOT}/ulp
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/InflateReader
  ${REPO_ROOT}/lib/uzlib/src
)
# The shipped source of passages, which a test checks parses and fits.
target_compile_definitions(DyadinkLiteraryClockTest PRIVATE
  LITERARY_CLOCK_PASSAGES="${REPO_ROOT}/scripts/literary_clock/passages.txt")
target_link_libraries(DyadinkLiteraryClockTest PRIVATE crosspoint_test_common ZLIB::ZLIB GTest::gtest_main)
gtest_discover_tests(DyadinkLiteraryClockTest)
# The generated fonts leave a field to its default.
set_source_files_properties(LiteraryClockTypeTest.cpp PROPERTIES COMPILE_OPTIONS -Wno-missing-field-initializers)

# Not a test: builds the literary clock's pack and its contact sheets
# (LiteraryClockPack.cpp). Needs zlib, for the PNGs.
add_executable(DyadinkLiteraryClockPack
  LiteraryClockPack.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/InflateReader/InflateReader.cpp
  ${REPO_ROOT}/lib/uzlib/src/tinflate.c
  ${REPO_ROOT}/ulp/clock_band.c
)
target_include_directories(DyadinkLiteraryClockPack PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../dyadink_preview
  ${REPO_ROOT}/src
  ${REPO_ROOT}/ulp
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/InflateReader
  ${REPO_ROOT}/lib/uzlib/src
)
target_link_libraries(DyadinkLiteraryClockPack PRIVATE crosspoint_test_common ZLIB::ZLIB)
set_source_files_properties(LiteraryClockPack.cpp PROPERTIES COMPILE_OPTIONS -Wno-missing-field-initializers)
