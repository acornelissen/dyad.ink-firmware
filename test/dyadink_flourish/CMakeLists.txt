# ulp/pet.c is plain C, built as C here as the ULP builds it.
enable_language(C)
add_executable(DyadinkFlourishTest FlourishTest.cpp ${REPO_ROOT}/ulp/pet.c)
target_include_directories(DyadinkFlourishTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/ulp)
target_link_libraries(DyadinkFlourishTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkFlourishTest)

# Not a test: writes contact sheets and GIFs of the flourishes for the owner
# (FlourishPreview.cpp).
find_package(ZLIB REQUIRED)
add_executable(DyadinkFlourishPreview
  FlourishPreview.cpp
  ${REPO_ROOT}/ulp/pet.c
  ${REPO_ROOT}/ulp/clock_band.c
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/InflateReader/InflateReader.cpp
  ${REPO_ROOT}/lib/uzlib/src/tinflate.c
)
target_include_directories(DyadinkFlourishPreview PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../dyadink_preview
  ${REPO_ROOT}/src
  ${REPO_ROOT}/ulp
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/InflateReader
  ${REPO_ROOT}/lib/uzlib/src
)
target_link_libraries(DyadinkFlourishPreview PRIVATE crosspoint_test_common ZLIB::ZLIB)
