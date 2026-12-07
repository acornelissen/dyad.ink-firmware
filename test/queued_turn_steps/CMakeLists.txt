add_executable(QueuedTurnStepsTest QueuedTurnStepsTest.cpp)
target_include_directories(QueuedTurnStepsTest PRIVATE ../../src/activities/reader)
target_link_libraries(QueuedTurnStepsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(QueuedTurnStepsTest)
