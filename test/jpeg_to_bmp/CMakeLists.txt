set(JPEGDEC_SOURCE_DIR "" CACHE PATH "Existing pinned JPEGDEC source for host tests")
if(NOT JPEGDEC_SOURCE_DIR)
  # The revision platformio.ini pins. Its own CMakeLists.txt is an ESP-IDF component: not built.
  FetchContent_Declare(jpegdec
    GIT_REPOSITORY https://github.com/bitbank2/JPEGDEC.git
    GIT_TAG 86282979224c8a32fd51e091ed5a35b0c699a52b
    SOURCE_SUBDIR no-build)
  FetchContent_MakeAvailable(jpegdec)
  set(JPEGDEC_SOURCE_DIR "${jpegdec_SOURCE_DIR}")
endif()
# The firmware's JPEGDEC patches (scripts/patch_jpegdec.py), each applied once.
file(GLOB JPEGDEC_PATCHES ${REPO_ROOT}/scripts/jpegdec_patches/*.patch)
list(SORT JPEGDEC_PATCHES)
foreach(patch ${JPEGDEC_PATCHES})
  execute_process(COMMAND git apply --check --reverse ${patch}
    WORKING_DIRECTORY ${JPEGDEC_SOURCE_DIR} RESULT_VARIABLE already OUTPUT_QUIET ERROR_QUIET)
  if(NOT already EQUAL 0)
    execute_process(COMMAND git apply ${patch} WORKING_DIRECTORY ${JPEGDEC_SOURCE_DIR} RESULT_VARIABLE applied)
    if(NOT applied EQUAL 0)
      message(FATAL_ERROR "JPEGDEC host dependency patch failed: ${patch}")
    endif()
  endif()
endforeach()
add_library(jpegdec_host STATIC ${JPEGDEC_SOURCE_DIR}/src/JPEGDEC.cpp)
target_include_directories(jpegdec_host PUBLIC ${JPEGDEC_SOURCE_DIR}/src)
target_compile_definitions(jpegdec_host PUBLIC __LINUX__)
target_compile_options(jpegdec_host PRIVATE -w)

# A cover-sized picture: the 1200x1500 grey JPEG in the image test book.
set(JPEG_TEST_IMAGES ${CMAKE_CURRENT_BINARY_DIR}/images)
file(MAKE_DIRECTORY ${JPEG_TEST_IMAGES})
execute_process(COMMAND ${CMAKE_COMMAND} -E tar xf ${REPO_ROOT}/test/epubs/test_jpeg_images.epub
  OEBPS/images/scaling_test.jpg WORKING_DIRECTORY ${JPEG_TEST_IMAGES} RESULT_VARIABLE extracted)
if(NOT extracted EQUAL 0)
  message(FATAL_ERROR "Could not extract the JPEG test image")
endif()

add_executable(JpegToBmpTest JpegToBmpTest.cpp
  ${REPO_ROOT}/lib/JpegToBmpConverter/JpegToBmpConverter.cpp
  ${REPO_ROOT}/lib/GfxRenderer/BitmapHelpers.cpp
  ${REPO_ROOT}/lib/GfxRenderer/BmpStreamWriter.cpp)
target_include_directories(JpegToBmpTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/test/gif_support/stubs
  ${REPO_ROOT}/test/chapter_html_slim_parser/stubs
  ${REPO_ROOT}/lib/JpegToBmpConverter
  ${REPO_ROOT}/lib/GfxRenderer
  ${REPO_ROOT}/lib/Memory)
target_compile_definitions(JpegToBmpTest PRIVATE
  JPEG_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}"
  JPEG_COVER="${JPEG_TEST_IMAGES}/OEBPS/images/scaling_test.jpg")
target_link_libraries(JpegToBmpTest PRIVATE crosspoint_test_common GTest::gtest_main jpegdec_host)
gtest_discover_tests(JpegToBmpTest)
