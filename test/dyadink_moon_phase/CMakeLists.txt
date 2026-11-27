add_executable(DyadinkMoonPhaseTest MoonPhaseTest.cpp)
target_include_directories(DyadinkMoonPhaseTest PRIVATE ../../src ../../ulp)
target_link_libraries(DyadinkMoonPhaseTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkMoonPhaseTest)
