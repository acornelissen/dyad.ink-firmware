#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iterator>

// Where the last sleep-time join found its network: the saved network's SSID,
// the access point and its channel. The next join tries that access point on
// that channel first, without a scan. No password: the saved credential
// supplies it.
namespace wifi_rejoin {

constexpr size_t SSID_MAX = 32;  // 802.11
// 2.4 GHz channels; the hint is only a shortcut, so anything else is dropped.
constexpr uint8_t CHANNEL_MIN = 1;
constexpr uint8_t CHANNEL_MAX = 14;
// On the known channel an access point that is there associates within about
// a second, so the rejoin gives up sooner than a full join. Once associated
// it waits for the address as long as a full join would: a slow DHCP server
// is not a moved access point.
constexpr unsigned long ASSOCIATE_TIMEOUT_MS = 4000;
constexpr unsigned long ADDRESS_TIMEOUT_MS = 10000;

inline bool keepWaiting(const unsigned long elapsedMs, const bool associated) {
  return elapsedMs < (associated ? ADDRESS_TIMEOUT_MS : ASSOCIATE_TIMEOUT_MS);
}

struct Hint {
  char ssid[SSID_MAX + 1];
  uint8_t bssid[6];
  uint8_t channel;
};

// A usable hint names an SSID, a unicast access point and a 2.4 GHz channel.
// Memory kept through a reset is checked with this before use.
inline bool usable(const Hint& h) {
  if (memchr(h.ssid, '\0', sizeof(h.ssid)) == nullptr || h.ssid[0] == '\0') return false;
  if (h.channel < CHANNEL_MIN || h.channel > CHANNEL_MAX) return false;
  if ((h.bssid[0] & 0x01) != 0) return false;  // group address
  return std::any_of(std::begin(h.bssid), std::end(h.bssid), [](uint8_t byte) { return byte != 0; });
}

// The hint for a live connection, or false when it would not be usable.
inline bool fromConnection(const char* ssid, const uint8_t* bssid, const int32_t channel, Hint& out) {
  out = {};
  if (ssid == nullptr || bssid == nullptr || strlen(ssid) > SSID_MAX) return false;
  if (channel < CHANNEL_MIN || channel > CHANNEL_MAX) return false;
  memcpy(out.ssid, ssid, strlen(ssid));
  memcpy(out.bssid, bssid, sizeof(out.bssid));
  out.channel = static_cast<uint8_t>(channel);
  if (usable(out)) return true;
  out = {};
  return false;
}

}  // namespace wifi_rejoin
