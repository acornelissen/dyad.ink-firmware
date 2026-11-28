#pragma once
#include <cstdint>

// dip-7cg.76.13: whether a screen can skip refreshing panel A because only
// panel B changed. Pure, so a host test can cover it.
namespace panel_a_refresh {

struct Inputs {
  bool firstRender;      // the first render since the screen was entered
  uint32_t lastHash;     // panel A's frame hash at this screen's last refresh
  uint32_t newHash;      // the frame hash now
  uint32_t countThen;    // panel A's refresh count right after that refresh
  uint32_t countNow;     // panel A's refresh count now
};

// Skip only when the same picture is already on the panel: the frame is the
// same and nothing else (a popup, another screen) refreshed panel A since.
inline bool canSkip(const Inputs& in) {
  return !in.firstRender && in.newHash == in.lastHash && in.countNow == in.countThen;
}

}  // namespace panel_a_refresh
