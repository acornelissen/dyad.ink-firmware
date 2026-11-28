#pragma once

#include <Arduino.h>

#include <cassert>
#include <cstdint>

// One time limit for a run of network requests, such as the work the device
// does on its way into sleep. While a RequestDeadline lives, every request
// that polls passed() as its HTTP abort check stops once the limit has passed:
// the one in flight fails as a network error, and later ones fail before they
// connect. One at a time, on the task that makes the requests.
class RequestDeadline {
 public:
  explicit RequestDeadline(const uint32_t limitMs) {
    assert(!active && "deadlines do not nest");
    start = static_cast<uint32_t>(millis());
    limit = limitMs;
    active = true;
  }
  ~RequestDeadline() { active = false; }
  RequestDeadline(const RequestDeadline&) = delete;
  RequestDeadline& operator=(const RequestDeadline&) = delete;

  // The HTTP client's abort check: true once the live deadline has passed.
  static bool passed() { return active && static_cast<uint32_t>(millis()) - start >= limit; }

 private:
  static inline bool active = false;
  static inline uint32_t start = 0;
  static inline uint32_t limit = 0;
};
