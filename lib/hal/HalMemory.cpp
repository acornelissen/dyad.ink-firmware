#include "HalMemory.h"

#include <esp_heap_caps.h>
#include <sdkconfig.h>

#include <cstdint>

namespace {
HalMemory::HeapStats readHeapStats(uint32_t capabilities) {
  return {heap_caps_get_free_size(capabilities), heap_caps_get_total_size(capabilities),
          heap_caps_get_minimum_free_size(capabilities), heap_caps_get_largest_free_block(capabilities)};
}

// Mirrors where PSRAM init turns on malloc routing: IDF's boot init always,
// Arduino's late psramAddToHeap() only without ISR-in-IRAM. Without the limit
// macro, assume no routing, which gives the internal figures as before.
#if defined(CONFIG_SPIRAM_USE_MALLOC) && defined(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL) && \
    (defined(CONFIG_SPIRAM_BOOT_INIT) || !defined(CONFIG_ARDUINO_ISR_IRAM))
constexpr bool MALLOC_USES_PSRAM = true;
// malloc keeps a request of this many bytes or fewer in internal RAM.
constexpr size_t MALLOC_ALWAYS_INTERNAL_BYTES = CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL;
#else
constexpr bool MALLOC_USES_PSRAM = false;
constexpr size_t MALLOC_ALWAYS_INTERNAL_BYTES = 0;
#endif
}  // namespace

HalMemory::HeapStats HalMemory::getDefaultHeap() { return readHeapStats(MALLOC_CAP_DEFAULT); }

HalMemory::HeapStats HalMemory::getInternalHeap() { return readHeapStats(MALLOC_CAP_INTERNAL); }

HalMemory::HeapStats HalMemory::getPsramHeap() { return readHeapStats(MALLOC_CAP_SPIRAM); }

HalMemory::HeapStats HalMemory::heapFor(const size_t bytes) {
  if (MALLOC_USES_PSRAM && bytes > MALLOC_ALWAYS_INTERNAL_BYTES) {
    // No PSRAM in the heap (not fitted, or init failed): malloc stays internal.
    const HeapStats psram = getPsramHeap();
    if (psram.totalBytes > 0) return psram;
  }
  return getInternalHeap();
}

bool HalMemory::canAllocate(const size_t bytes, const size_t reserveBytes) {
  // A block in PSRAM still needs internal headroom for everything else.
  const HeapStats pool = heapFor(bytes);
  return pool.largestBlockBytes >= bytes && pool.freeBytes >= bytes + reserveBytes &&
         getInternalHeap().freeBytes >= reserveBytes;
}

void HalMemory::PsramDeleter::operator()(uint8_t* buffer) const { heap_caps_free(buffer); }

HalMemory::PsramBuffer HalMemory::allocatePsram(size_t bytes) {
  // Capability allocation is required to keep image caches out of internal RAM;
  // the owning handle releases this block through the matching heap API.
  return PsramBuffer(static_cast<uint8_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
}
