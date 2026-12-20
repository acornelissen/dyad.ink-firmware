#pragma once

#include "network/TransferResult.h"

namespace transfer_status {

struct Status {
  TransferResult result = TransferResult::Waiting;
  bool reconnecting = false;
  uint16_t minutes = 0;

  bool operator==(const Status&) const = default;
};

// While there is plenty of time show the policy. Only repaint at the last few thresholds.
constexpr uint16_t minutes(const uint32_t timeout, const uint32_t idle) {
  constexpr uint32_t minute = 60000;
  if (!timeout) return 0;
  const uint32_t left = idle < timeout ? timeout - idle : 0;
  if (left <= minute) return 1;
  if (left <= 2 * minute) return 2;
  if (left <= 5 * minute) return 5;
  return static_cast<uint16_t>(timeout / minute);
}

}  // namespace transfer_status
