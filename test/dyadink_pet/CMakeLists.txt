# ulp/pet.c is plain C, built as C here as the ULP builds it.
enable_language(C)
add_executable(DyadinkPetTest PetTest.cpp PetStatsTest.cpp HomePetTest.cpp PetFloorTest.cpp PetFacingTest.cpp ../../ulp/pet.c)
target_include_directories(DyadinkPetTest PRIVATE ../../src ../../ulp)
target_link_libraries(DyadinkPetTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(DyadinkPetTest)
