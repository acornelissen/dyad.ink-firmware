#pragma once

#include <string>

// dip-7cg.54: the address File transfer shows on panel B. On a joined network
// the device is found by its IP, with the mDNS name as the second way in; in
// hotspot mode the name is the first (the IP is the fallback). No trailing
// slash: it is the line the person types.
namespace transfer_address {

struct Address {
  std::string primary;
  std::string alternative;
};

inline Address make(const bool hotspot, const std::string& mdnsHost, const std::string& ip) {
  const std::string byName = mdnsHost.empty() ? std::string() : "http://" + mdnsHost + ".local";
  const std::string byIp = ip.empty() ? std::string() : "http://" + ip;
  const std::string& first = hotspot ? byName : byIp;
  const std::string& second = hotspot ? byIp : byName;
  if (first.empty()) return Address{second, std::string()};
  return Address{first, second};
}

}  // namespace transfer_address
