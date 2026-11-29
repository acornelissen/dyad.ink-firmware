add_executable(DyadinkReaderRecordsTest ReaderRecordsTest.cpp ../../src/dyadink/ReaderRecords.cpp
                                        ../../src/dyadink/PaceStore.cpp ../../lib/SafeWrite/SafeWrite.cpp)
target_include_directories(DyadinkReaderRecordsTest BEFORE PRIVATE ../dyadink_pace_store/stubs ../../src/dyadink
                                                                   ../../src ../../lib/SafeWrite)
target_link_libraries(DyadinkReaderRecordsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkReaderRecordsTest)
