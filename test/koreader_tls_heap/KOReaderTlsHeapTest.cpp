#include <KOReaderTlsHeap.h>
#include <esp_heap_caps.h>
#include <gtest/gtest.h>

// Built once per sdkconfig. EXPECT_PSRAM_ROUTING says whether that build's
// malloc sends large requests to PSRAM.
#ifndef EXPECT_PSRAM_ROUTING
#error "EXPECT_PSRAM_ROUTING must be set by the build"
#endif

namespace {

constexpr fakeheap::Pool PLENTY_OF_PSRAM{8000000, 8388608, 7000000, 4000000};
constexpr fakeheap::Pool NO_PSRAM{0, 0, 0, 0};

class KOSyncTlsHeap : public ::testing::Test {
 protected:
  void SetUp() override { fakeheap::psram = EXPECT_PSRAM_ROUTING ? PLENTY_OF_PSRAM : NO_PSRAM; }
};

TEST_F(KOSyncTlsHeap, EnoughInternalRamPasses) {
  fakeheap::internal = {60000, 300000, 50000, 40000};
  EXPECT_TRUE(kosyncTlsHeapFits());
}

TEST_F(KOSyncTlsHeap, InternalFloorIsInclusive) {
  fakeheap::internal = {KOSYNC_TLS_MIN_FREE, 300000, 30000, KOSYNC_TLS_MIN_BLOCK};
  EXPECT_TRUE(kosyncTlsHeapFits());
}

// wolfSSL's small blocks and lwIP's buffers stay in internal RAM, so PSRAM
// must not make up for a short internal heap.
TEST_F(KOSyncTlsHeap, LowInternalRamRefusesWhateverPsramHas) {
  fakeheap::internal = {KOSYNC_TLS_MIN_FREE - 1, 300000, 20000, 30000};
  EXPECT_FALSE(kosyncTlsHeapFits());
}

// The record buffer is above the always-internal limit, so it needs its
// block in the pool malloc tries first.
TEST_F(KOSyncTlsHeap, RecordBlockIsAskedOfThePoolItLandsIn) {
  fakeheap::internal = {60000, 300000, 50000, KOSYNC_TLS_MIN_BLOCK - 1};
  EXPECT_EQ(kosyncTlsHeapFits(), EXPECT_PSRAM_ROUTING);
}

}  // namespace
