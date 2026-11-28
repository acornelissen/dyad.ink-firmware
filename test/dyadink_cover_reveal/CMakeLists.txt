add_executable(DyadinkCoverRevealTest CoverRevealTest.cpp ${REPO_ROOT}/src/dyadink/CoverDust.cpp
  ${REPO_ROOT}/src/dyadink/CoverScenery.cpp)
target_include_directories(DyadinkCoverRevealTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/ulp)
target_link_libraries(DyadinkCoverRevealTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkCoverRevealTest)

# Not a test: writes preview PNGs of the cover that wears in for the owner
# (RevealPreview.cpp).
find_package(ZLIB REQUIRED)
add_executable(DyadinkRevealPreview
  RevealPreview.cpp
  ${REPO_ROOT}/src/dyadink/CoverFrame.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/InflateReader/InflateReader.cpp
  ${REPO_ROOT}/lib/uzlib/src/tinflate.c
  ${REPO_ROOT}/ulp/clock_band.c
)
target_include_directories(DyadinkRevealPreview PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../dyadink_preview
  ${REPO_ROOT}/src
  ${REPO_ROOT}/ulp
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/InflateReader
  ${REPO_ROOT}/lib/uzlib/src
)
target_link_libraries(DyadinkRevealPreview PRIVATE crosspoint_test_common ZLIB::ZLIB)
