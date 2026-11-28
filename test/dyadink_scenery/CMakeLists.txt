add_executable(DyadinkSceneryTest CoverSceneryTest.cpp ${REPO_ROOT}/src/dyadink/CoverScenery.cpp
  ${REPO_ROOT}/src/dyadink/CoverDust.cpp)
target_include_directories(DyadinkSceneryTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/ulp)
target_link_libraries(DyadinkSceneryTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkSceneryTest)

# Not a test: writes preview PNGs of the scenery for the owner (SceneryPreview.cpp).
# ulp/pet.c is plain C, built as C as the ULP builds it.
enable_language(C)
find_package(ZLIB REQUIRED)
add_executable(DyadinkSceneryPreview
  SceneryPreview.cpp
  ${REPO_ROOT}/src/dyadink/CoverScenery.cpp
  ${REPO_ROOT}/src/dyadink/CoverFrame.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/InflateReader/InflateReader.cpp
  ${REPO_ROOT}/lib/uzlib/src/tinflate.c
  ${REPO_ROOT}/ulp/clock_band.c
  ${REPO_ROOT}/ulp/pet.c
)
target_include_directories(DyadinkSceneryPreview PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../dyadink_preview
  ${REPO_ROOT}/src
  ${REPO_ROOT}/ulp
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/InflateReader
  ${REPO_ROOT}/lib/uzlib/src
)
target_link_libraries(DyadinkSceneryPreview PRIVATE crosspoint_test_common ZLIB::ZLIB)
