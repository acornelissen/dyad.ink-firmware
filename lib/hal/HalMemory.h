#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

class HalMemory {
 public:
  struct HeapStats {
    size_t freeBytes;
    size_t totalBytes;
    size_t minFreeBytes;
    size_t largestBlockBytes;
  };

  struct PsramDeleter {
    void operator()(uint8_t* buffer) const;
  };
  using PsramBuffer = std::unique_ptr<uint8_t[], PsramDeleter>;
  // Never falls back to internal RAM. Null on allocation failure or absent PSRAM.
  static PsramBuffer allocatePsram(size_t bytes);

  // Default-capability memory includes PSRAM when registered with the allocator.
  static HeapStats getDefaultHeap();
  static HeapStats getInternalHeap();
  static HeapStats getPsramHeap();

  // Figures for the pool malloc() and new try first for one block of `bytes`.
  // When the build routes malloc to PSRAM and PSRAM is present, a request above
  // CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL reads the PSRAM heap. Every other
  // request reads the internal heap, the same figures as ESP.getFreeHeap() and
  // ESP.getMaxAllocHeap(). malloc tries the other pool if the first is full;
  // this does not count that. Use it to ask whether a block fits, not to keep
  // internal headroom.
  static HeapStats heapFor(size_t bytes);

  // True when one malloc() of `bytes` should fit in the pool heapFor() names
  // and leave `reserveBytes` free there and in internal RAM. Without PSRAM
  // routing this is internal free >= bytes + reserve, plus the block.
  static bool canAllocate(size_t bytes, size_t reserveBytes);
};
