#pragma once
#include <cstddef>

// One pool on the host; tests shrink it to reach the low-memory guards.
namespace fake {
inline size_t heapBytes = 1024 * 1024;
}  // namespace fake

struct HalMemory {
  struct HeapStats {
    size_t freeBytes;
    size_t largestBlockBytes;
  };
  static HeapStats getDefaultHeap() { return {fake::heapBytes, fake::heapBytes}; }
  static HeapStats getInternalHeap() { return getDefaultHeap(); }
  static HeapStats heapFor(size_t) { return getDefaultHeap(); }
};
