# ulp/pet.c is plain C, built as C here as the ULP builds it: the dust and the
# cover pet's mood must agree.
enable_language(C)
add_executable(DyadinkDustTest CoverDustTest.cpp ${REPO_ROOT}/src/dyadink/CoverDust.cpp
  ${REPO_ROOT}/src/dyadink/CoverScenery.cpp ${REPO_ROOT}/ulp/pet.c)
target_include_directories(DyadinkDustTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/ulp)
target_link_libraries(DyadinkDustTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkDustTest)

# Not a test: writes preview PNGs of the dust for the owner (DustPreview.cpp).
find_package(ZLIB REQUIRED)
add_executable(DyadinkDustPreview
  DustPreview.cpp
  ${REPO_ROOT}/src/dyadink/CoverDust.cpp
  ${REPO_ROOT}/src/dyadink/CoverFrame.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/InflateReader/InflateReader.cpp
  ${REPO_ROOT}/lib/uzlib/src/tinflate.c
  ${REPO_ROOT}/ulp/clock_band.c
)
target_include_directories(DyadinkDustPreview PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../dyadink_preview
  ${REPO_ROOT}/src
  ${REPO_ROOT}/ulp
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/InflateReader
  ${REPO_ROOT}/lib/uzlib/src
)
target_link_libraries(DyadinkDustPreview PRIVATE crosspoint_test_common ZLIB::ZLIB)
