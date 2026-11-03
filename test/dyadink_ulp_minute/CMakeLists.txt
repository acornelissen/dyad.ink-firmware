add_executable(DyadinkUlpMinuteTest UlpMinuteTest.cpp)
target_include_directories(DyadinkUlpMinuteTest PRIVATE ../../src)
target_link_libraries(DyadinkUlpMinuteTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkUlpMinuteTest)
