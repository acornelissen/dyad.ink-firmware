#pragma once

#include <cstddef>

// Host-test stub: the test sets the PSRAM size the manager sees.
inline size_t halMemoryTestPsramBytes = 0;

class HalMemory {
 public:
  struct HeapStats {
    size_t freeBytes;
    size_t totalBytes;
    size_t minFreeBytes;
    size_t largestBlockBytes;
  };
  static HeapStats getPsramHeap() {
    return {halMemoryTestPsramBytes, halMemoryTestPsramBytes, halMemoryTestPsramBytes, halMemoryTestPsramBytes};
  }
};
