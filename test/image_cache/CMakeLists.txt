add_executable(ImageCacheTest ImageCacheTest.cpp ${REPO_ROOT}/lib/ImageCache/ImageCache.cpp)
target_include_directories(ImageCacheTest BEFORE PRIVATE stubs ${REPO_ROOT}/lib/ImageCache)
target_link_libraries(ImageCacheTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ImageCacheTest)
