# One build per sdkconfig: heapFor() reads the routing macros at compile time.
# Arguments: config directory under stubs/, whether malloc routes to PSRAM.
function(add_heap_for_test config routing)
  set(target HalMemoryHeapForTest_${config})
  add_executable(${target}
    HalMemoryHeapForTest.cpp
    ${REPO_ROOT}/lib/hal/HalMemory.cpp
  )
  target_include_directories(${target} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs/${config}
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs/common
    ${REPO_ROOT}/lib/hal
  )
  target_compile_definitions(${target} PRIVATE EXPECT_PSRAM_ROUTING=${routing} ALWAYS_INTERNAL_BYTES=16384)
  target_link_libraries(${target} PRIVATE crosspoint_test_common GTest::gtest_main)
  gtest_discover_tests(${target} TEST_PREFIX "${config}.")
endfunction()

add_heap_for_test(psram_malloc 1)
add_heap_for_test(internal_malloc 0)
add_heap_for_test(arduino_isr_iram 0)
add_heap_for_test(no_psram 0)
