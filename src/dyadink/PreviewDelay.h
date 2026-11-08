#pragma once

#include <atomic>
#include <cstdint>
#include <string>

// A book with no preview cover yet is drawn with a placeholder straight away;
// the cover is made once the focus has rested on it, so moving through a list
// never waits for one. shouldMake() runs on the render task; takeDue() on the
// main loop, which asks for the repaint that makes the cover.
namespace preview_delay {

constexpr uint32_t REST_MS = 400;

class Delay {
 public:
  // Each time a book with a missing cover is shown. True when it should be made
  // now; true once per visit, so a cover that cannot be made is not retried.
  bool shouldMake(const std::string& path, const uint32_t now) {
    if (path != path_) {
      path_ = path;
      attempted_ = false;
      readyAt_.store(now + REST_MS);
      armed_.store(true);
      return false;
    }
    if (attempted_ || !rested(now)) return false;
    attempted_ = true;
    armed_.store(false);
    return true;
  }

  // True once when the focus has rested, so one repaint is requested.
  bool takeDue(const uint32_t now) {
    if (!armed_.load() || !rested(now)) return false;
    return armed_.exchange(false);
  }

  // The focused item needs no cover.
  void clear() {
    armed_.store(false);
    path_.clear();
    attempted_ = false;
  }

 private:
  bool rested(const uint32_t now) const { return static_cast<int32_t>(now - readyAt_.load()) >= 0; }

  std::string path_;
  bool attempted_ = false;
  std::atomic<uint32_t> readyAt_{0};
  std::atomic<bool> armed_{false};
};

}  // namespace preview_delay
