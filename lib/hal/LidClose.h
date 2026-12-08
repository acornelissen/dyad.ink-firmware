#pragma once

#include <cstdint>

// A closed lid sleeps the board once it has stayed shut for SLEEP_AFTER_MS,
// so a lid closed and opened again at once (a peek, a bump) leaves the board
// awake. Fed the lid's level on each pass of the main loop.
namespace lid_close {

constexpr uint32_t SLEEP_AFTER_MS = 1000;

enum class Change { None, Closed, Opened };

class Delay {
 public:
  Change update(const bool closed, const uint32_t now) {
    if (closed == closed_) return Change::None;
    closed_ = closed;
    closedAt_ = now;
    return closed ? Change::Closed : Change::Opened;
  }

  // How long until the sleep is due: 0 once it is, UINT32_MAX with the lid
  // open. Times are millis(); the difference survives its wrap.
  uint32_t msUntilSleep(const uint32_t now) const {
    if (!closed_) return UINT32_MAX;
    const uint32_t shut = now - closedAt_;
    return shut >= SLEEP_AFTER_MS ? 0 : SLEEP_AFTER_MS - shut;
  }

 private:
  bool closed_ = false;
  uint32_t closedAt_ = 0;
};

}  // namespace lid_close
