#pragma once

#include <cstddef>
#include <cstdint>

// Host-test stub: the heap figures InflateStream logs when an allocation fails.
class HalMemory {
 public:
  struct HeapStats {
    size_t freeBytes;
    size_t totalBytes;
    size_t minFreeBytes;
    size_t largestBlockBytes;
  };
  static HeapStats getDefaultHeap() { return {SIZE_MAX, SIZE_MAX, SIZE_MAX, SIZE_MAX}; }
  static HeapStats getPsramHeap() { return {0, 0, 0, 0}; }
};
