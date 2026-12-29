# Built as dyad.ink Rev A, a board that requires its own tag.
add_executable(FirmwareBoardTagTest FirmwareBoardTagTest.cpp ${REPO_ROOT}/src/network/FirmwareBoardTag.cpp)
target_include_directories(FirmwareBoardTagTest BEFORE PRIVATE stubs ${REPO_ROOT}/src/network)
target_compile_definitions(FirmwareBoardTagTest PRIVATE FREEINK_DEVICE_DYADINK=1)
target_link_libraries(FirmwareBoardTagTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(FirmwareBoardTagTest)

# The same tests as Rev B, which must refuse Rev A's image and be refused by it.
add_executable(FirmwareBoardTagRevBTest FirmwareBoardTagTest.cpp ${REPO_ROOT}/src/network/FirmwareBoardTag.cpp)
target_include_directories(FirmwareBoardTagRevBTest BEFORE PRIVATE stubs ${REPO_ROOT}/src/network)
target_compile_definitions(FirmwareBoardTagRevBTest PRIVATE FREEINK_DEVICE_DYADINK=1 FREEINK_DYADINK_REV_B=1)
target_link_libraries(FirmwareBoardTagRevBTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(FirmwareBoardTagRevBTest TEST_PREFIX RevB.)
