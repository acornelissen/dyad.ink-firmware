#include <gtest/gtest.h>

#include "dyadink/TransferAddress.h"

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
