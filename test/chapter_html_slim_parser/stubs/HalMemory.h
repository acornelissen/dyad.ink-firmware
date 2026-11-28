#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>

// Host-test stub: the test sets the PSRAM size the code sees and reads back what it allocated.
inline size_t halMemoryTestPsramBytes = 0;
inline int halMemoryTestPsramAllocations = 0;
inline size_t halMemoryTestPsramLive = 0;

class HalMemory {
 public:
  struct HeapStats {
    size_t freeBytes;
    size_t totalBytes;
    size_t minFreeBytes;
    size_t largestBlockBytes;
  };

  struct PsramDeleter {
    void operator()(uint8_t* buffer) const {
      if (!buffer) return;
      auto* header = reinterpret_cast<size_t*>(buffer) - 2;
      halMemoryTestPsramLive -= header[0];
      std::free(header);
    }
  };
  using PsramBuffer = std::unique_ptr<uint8_t[], PsramDeleter>;

  // Null without PSRAM, as on the device.
  static PsramBuffer allocatePsram(const size_t bytes) {
    halMemoryTestPsramAllocations++;
    if (halMemoryTestPsramBytes == 0) return PsramBuffer(nullptr);
    auto* header = static_cast<size_t*>(std::malloc(2 * sizeof(size_t) + bytes));
    if (!header) return PsramBuffer(nullptr);
    header[0] = bytes;
    halMemoryTestPsramLive += bytes;
    return PsramBuffer(reinterpret_cast<uint8_t*>(header + 2));
  }

  static HeapStats getPsramHeap() {
    return {halMemoryTestPsramBytes, halMemoryTestPsramBytes, halMemoryTestPsramBytes, halMemoryTestPsramBytes};
  }

  // Internal RAM is never the limit in these tests.
  static HeapStats getInternalHeap() { return {SIZE_MAX, SIZE_MAX, SIZE_MAX, SIZE_MAX}; }
  static HeapStats heapFor(size_t) { return getInternalHeap(); }
  static bool canAllocate(size_t, size_t) { return true; }
};
