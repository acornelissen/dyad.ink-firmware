#include <HalMemory.h>
#include <esp_heap_caps.h>
#include <gtest/gtest.h>

#include <cstddef>

// Built once per sdkconfig. EXPECT_PSRAM_ROUTING says whether that build's
// malloc sends large requests to PSRAM; ALWAYS_INTERNAL_BYTES is its limit.
#ifndef EXPECT_PSRAM_ROUTING
#error "EXPECT_PSRAM_ROUTING must be set by the build"
#endif
#ifndef ALWAYS_INTERNAL_BYTES
#error "ALWAYS_INTERNAL_BYTES must be set by the build"
#endif

namespace {

constexpr fakeheap::Pool INTERNAL{60000, 300000, 40000, 30000};
constexpr fakeheap::Pool PSRAM{8000000, 8388608, 7000000, 4000000};

void expectPool(const HalMemory::HeapStats& stats, const fakeheap::Pool& pool) {
  EXPECT_EQ(stats.freeBytes, pool.freeBytes);
  EXPECT_EQ(stats.totalBytes, pool.totalBytes);
  EXPECT_EQ(stats.minFreeBytes, pool.minFreeBytes);
  EXPECT_EQ(stats.largestBlockBytes, pool.largestBlockBytes);
}

class HeapFor : public ::testing::Test {
 protected:
  void SetUp() override {
    fakeheap::internal = INTERNAL;
    fakeheap::psram = PSRAM;
  }
};

TEST_F(HeapFor, SmallRequestReadsInternalHeap) {
  expectPool(HalMemory::heapFor(0), INTERNAL);
  expectPool(HalMemory::heapFor(64), INTERNAL);
  expectPool(HalMemory::heapFor(4096), INTERNAL);
}

TEST_F(HeapFor, RequestAtTheLimitStaysInternal) { expectPool(HalMemory::heapFor(ALWAYS_INTERNAL_BYTES), INTERNAL); }

TEST_F(HeapFor, RequestAboveTheLimitReadsThePoolMallocPicks) {
  const fakeheap::Pool& expected = EXPECT_PSRAM_ROUTING ? PSRAM : INTERNAL;
  expectPool(HalMemory::heapFor(ALWAYS_INTERNAL_BYTES + 1), expected);
  expectPool(HalMemory::heapFor(96 * 1024), expected);
}

TEST_F(HeapFor, LargeRequestReadsInternalHeapWhenNoPsramIsInTheHeap) {
  fakeheap::psram = {0, 0, 0, 0};
  expectPool(HalMemory::heapFor(96 * 1024), INTERNAL);
}

TEST_F(HeapFor, FullPsramStillReportsPsram) {
  // malloc tries PSRAM first even when it is nearly full; the caller sees that.
  fakeheap::psram = {100, 8388608, 100, 100};
  expectPool(HalMemory::heapFor(96 * 1024), EXPECT_PSRAM_ROUTING ? fakeheap::psram : INTERNAL);
}

TEST_F(HeapFor, InternalFiguresMatchGetInternalHeap) {
  // Without routing, heapFor must equal what callers read today.
  const HalMemory::HeapStats internal = HalMemory::getInternalHeap();
  const HalMemory::HeapStats small = HalMemory::heapFor(1024);
  EXPECT_EQ(small.freeBytes, internal.freeBytes);
  EXPECT_EQ(small.largestBlockBytes, internal.largestBlockBytes);
}

}  // namespace
