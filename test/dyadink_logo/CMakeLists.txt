add_executable(DyadinkLogoTest LogoTest.cpp)
target_include_directories(DyadinkLogoTest PRIVATE ../../src)
target_link_libraries(DyadinkLogoTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkLogoTest)
