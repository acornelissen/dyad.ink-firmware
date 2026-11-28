# One build per sdkconfig, reusing the fake heap from hal_memory.
function(add_kosync_tls_heap_test config routing)
  set(target KOReaderTlsHeapTest_${config})
  add_executable(${target}
    KOReaderTlsHeapTest.cpp
    ${REPO_ROOT}/lib/hal/HalMemory.cpp
  )
  target_include_directories(${target} PRIVATE
    ${REPO_ROOT}/test/hal_memory/stubs/${config}
    ${REPO_ROOT}/test/hal_memory/stubs/common
    ${REPO_ROOT}/lib/hal
    ${REPO_ROOT}/lib/KOReaderSync
  )
  target_compile_definitions(${target} PRIVATE EXPECT_PSRAM_ROUTING=${routing})
  target_link_libraries(${target} PRIVATE crosspoint_test_common GTest::gtest_main)
  gtest_discover_tests(${target} TEST_PREFIX "${config}.")
endfunction()

add_kosync_tls_heap_test(psram_malloc 1)
add_kosync_tls_heap_test(no_psram 0)
