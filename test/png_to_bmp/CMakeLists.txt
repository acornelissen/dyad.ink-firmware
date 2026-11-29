# A 400x500 8-bit grey PNG from the PNG test book.
set(PNG_TEST_IMAGES ${CMAKE_CURRENT_BINARY_DIR}/images)
file(MAKE_DIRECTORY ${PNG_TEST_IMAGES})
execute_process(COMMAND ${CMAKE_COMMAND} -E tar xf ${REPO_ROOT}/test/epubs/test_png_images.epub
  OEBPS/images/gradient_test.png WORKING_DIRECTORY ${PNG_TEST_IMAGES} RESULT_VARIABLE extracted)
if(NOT extracted EQUAL 0)
  message(FATAL_ERROR "Could not extract the PNG test image")
endif()

add_executable(PngToBmpTest PngToBmpTest.cpp
  ${REPO_ROOT}/lib/PngToBmpConverter/PngToBmpConverter.cpp
  ${REPO_ROOT}/lib/miniz/src/InflateStream.cpp
  ${REPO_ROOT}/lib/miniz/src/miniz_impl.c
  ${REPO_ROOT}/lib/Memory/BuildScratch.cpp
  ${REPO_ROOT}/lib/GfxRenderer/BitmapHelpers.cpp
  ${REPO_ROOT}/lib/GfxRenderer/BmpStreamWriter.cpp)
# This directory's HalMemory.h comes before the parser stubs' one.
target_include_directories(PngToBmpTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/test/jpeg_to_bmp/stubs
  ${REPO_ROOT}/test/gif_support/stubs
  ${REPO_ROOT}/test/chapter_html_slim_parser/stubs
  ${REPO_ROOT}/lib/PngToBmpConverter
  ${REPO_ROOT}/lib/GfxRenderer
  ${REPO_ROOT}/lib/Memory
  ${REPO_ROOT}/lib/miniz/src)
target_compile_definitions(PngToBmpTest PRIVATE PNG_PICTURE="${PNG_TEST_IMAGES}/OEBPS/images/gradient_test.png")
target_link_libraries(PngToBmpTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(PngToBmpTest)
