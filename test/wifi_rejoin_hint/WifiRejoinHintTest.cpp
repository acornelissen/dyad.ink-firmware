// The sleep-time join's rejoin hint: which connections make one, and which
// remembered contents are refused.
#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "network/WifiRejoinHint.h"

using wifi_rejoin::Hint;

namespace {
const uint8_t AP[6] = {0x24, 0x5A, 0x4C, 0x11, 0x22, 0x33};

Hint goodHint() {
  Hint h{};
  EXPECT_TRUE(wifi_rejoin::fromConnection("Home", AP, 6, h));
  return h;
}
}  // namespace

TEST(WifiRejoinHint, ConnectionMakesAHint) {
  const Hint h = goodHint();
  EXPECT_STREQ(h.ssid, "Home");
  EXPECT_EQ(0, memcmp(h.bssid, AP, sizeof(AP)));
  EXPECT_EQ(h.channel, 6);
  EXPECT_TRUE(wifi_rejoin::usable(h));
}

TEST(WifiRejoinHint, LongestSsidFits) {
  const std::string ssid(wifi_rejoin::SSID_MAX, 'x');
  Hint h{};
  ASSERT_TRUE(wifi_rejoin::fromConnection(ssid.c_str(), AP, 1, h));
  EXPECT_EQ(std::string(h.ssid), ssid);
}

TEST(WifiRejoinHint, BadConnectionsMakeNone) {
  Hint h{};
  const std::string tooLong(wifi_rejoin::SSID_MAX + 1, 'x');
  EXPECT_FALSE(wifi_rejoin::fromConnection(tooLong.c_str(), AP, 6, h));
  EXPECT_FALSE(wifi_rejoin::fromConnection("", AP, 6, h));
  EXPECT_FALSE(wifi_rejoin::fromConnection(nullptr, AP, 6, h));
  EXPECT_FALSE(wifi_rejoin::fromConnection("Home", nullptr, 6, h));
  EXPECT_FALSE(wifi_rejoin::fromConnection("Home", AP, 0, h));   // not connected
  EXPECT_FALSE(wifi_rejoin::fromConnection("Home", AP, 15, h));  // not 2.4 GHz
  EXPECT_FALSE(wifi_rejoin::fromConnection("Home", AP, 36, h));
  const uint8_t none[6] = {};
  EXPECT_FALSE(wifi_rejoin::fromConnection("Home", none, 6, h));
  const uint8_t group[6] = {0x01, 0x00, 0x5E, 0x00, 0x00, 0x01};
  EXPECT_FALSE(wifi_rejoin::fromConnection("Home", group, 6, h));
  EXPECT_FALSE(wifi_rejoin::usable(h));  // a refused connection leaves no hint behind
}

// Memory kept through a reset holds whatever it held: anything malformed is
// refused rather than handed to the radio.
TEST(WifiRejoinHint, MalformedMemoryIsRefused) {
  Hint h = goodHint();
  memset(h.ssid, 'x', sizeof(h.ssid));  // no terminator
  EXPECT_FALSE(wifi_rejoin::usable(h));

  h = goodHint();
  h.channel = 0;
  EXPECT_FALSE(wifi_rejoin::usable(h));
  h.channel = 200;
  EXPECT_FALSE(wifi_rejoin::usable(h));

  h = goodHint();
  memset(h.bssid, 0xFF, sizeof(h.bssid));  // broadcast
  EXPECT_FALSE(wifi_rejoin::usable(h));

  Hint zero{};
  EXPECT_FALSE(wifi_rejoin::usable(zero));
}

// An access point that does not associate is given up on sooner than a full
// join's deadline; one that has associated gets the full deadline for DHCP.
TEST(WifiRejoinHint, WaitsLongerOnceAssociated) {
  EXPECT_TRUE(wifi_rejoin::keepWaiting(0, false));
  EXPECT_TRUE(wifi_rejoin::keepWaiting(wifi_rejoin::ASSOCIATE_TIMEOUT_MS - 1, false));
  EXPECT_FALSE(wifi_rejoin::keepWaiting(wifi_rejoin::ASSOCIATE_TIMEOUT_MS, false));
  EXPECT_TRUE(wifi_rejoin::keepWaiting(wifi_rejoin::ASSOCIATE_TIMEOUT_MS, true));
  EXPECT_FALSE(wifi_rejoin::keepWaiting(wifi_rejoin::ADDRESS_TIMEOUT_MS, true));
  EXPECT_LT(wifi_rejoin::ASSOCIATE_TIMEOUT_MS, wifi_rejoin::ADDRESS_TIMEOUT_MS);
}
