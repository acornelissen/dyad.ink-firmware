#include <gtest/gtest.h>

#include "dyadink/AwakeHold.h"
#include "dyadink/TransferAddress.h"
#include "dyadink/TransferStatus.h"

TEST(TransferAddress, JoinedNetworkLeadsWithTheIp) {
  const auto a = transfer_address::make(false, "crosspoint", "192.168.1.42");
  EXPECT_EQ(a.primary, "http://192.168.1.42");
  EXPECT_EQ(a.alternative, "http://crosspoint.local");
}

TEST(TransferAddress, HotspotLeadsWithTheName) {
  const auto a = transfer_address::make(true, "crosspoint", "192.168.4.1");
  EXPECT_EQ(a.primary, "http://crosspoint.local");
  EXPECT_EQ(a.alternative, "http://192.168.4.1");
}

TEST(TransferAddress, WithoutAnIpTheNameStandsAlone) {
  const auto a = transfer_address::make(false, "crosspoint", "");
  EXPECT_EQ(a.primary, "http://crosspoint.local");
  EXPECT_TRUE(a.alternative.empty());
}

TEST(TransferAddress, WithoutANameTheIpStandsAlone) {
  const auto a = transfer_address::make(true, "", "192.168.4.1");
  EXPECT_EQ(a.primary, "http://192.168.4.1");
  EXPECT_TRUE(a.alternative.empty());
}

TEST(TransferStatus, OnlyWarnsAtCoarseIdleThresholds) {
  constexpr uint32_t min = 60000;
  using transfer_status::minutes;
  EXPECT_EQ(minutes(awake_hold::waitingTimeout(2 * min), 0), 10);
  EXPECT_EQ(minutes(0, 20 * min), 0);
  EXPECT_EQ(minutes(10 * min, 0), 10);
  EXPECT_EQ(minutes(10 * min, 5 * min - 1), 10);
  EXPECT_EQ(minutes(10 * min, 5 * min), 5);
  EXPECT_EQ(minutes(10 * min, 8 * min), 2);
  EXPECT_EQ(minutes(10 * min, 9 * min), 1);
  EXPECT_EQ(minutes(10 * min, 11 * min), 1);
  EXPECT_EQ(minutes(30 * min, 1), 30);
}
