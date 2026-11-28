add_executable(DyadinkJacketTest
  JacketTest.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)
target_include_directories(DyadinkJacketTest PRIVATE
  ${REPO_ROOT}/src
  ${REPO_ROOT}/ulp
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
)
target_link_libraries(DyadinkJacketTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkJacketTest)

# Not a test: writes preview PNGs of jackets for the owner (JacketPreview.cpp).
find_package(ZLIB REQUIRED)
enable_language(C)
add_executable(DyadinkJacketPreview
  JacketPreview.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/InflateReader/InflateReader.cpp
  ${REPO_ROOT}/lib/uzlib/src/tinflate.c
  ${REPO_ROOT}/ulp/clock_band.c
)
target_include_directories(DyadinkJacketPreview PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../dyadink_preview
  ${REPO_ROOT}/src
  ${REPO_ROOT}/ulp
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/InflateReader
  ${REPO_ROOT}/lib/uzlib/src
)
target_link_libraries(DyadinkJacketPreview PRIVATE crosspoint_test_common ZLIB::ZLIB)
