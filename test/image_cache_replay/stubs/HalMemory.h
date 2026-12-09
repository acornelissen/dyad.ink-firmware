#pragma once
#include <cstddef>

namespace HalMemory {
struct Heap {
  size_t freeBytes;
  size_t largestBlockBytes;
};
using HeapStats = Heap;
inline Heap getInternalHeap() { return {1024 * 1024, 1024 * 1024}; }
// One pool on the host, and every allocation fits.
inline Heap heapFor(size_t) { return getInternalHeap(); }
inline bool canAllocate(size_t, size_t) { return true; }
}  // namespace HalMemory
