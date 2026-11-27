#pragma once

// dip-7cg.75.8: the panels are hidden with the lid closed, so a sleep started
// with the lid closed keeps both pages as they are, as Quick Resume does, and
// spends no refresh on a sleep screen nobody sees. An idle-timeout sleep or
// "Sleep now" with the lid open still draws its sleep screen.
namespace lid_sleep {

struct Inputs {
  bool sleepScreenIsQuickResume;     // the sleep screen setting is Quick Resume
  bool fromTimeout;                  // the sleep is the idle timeout's
  bool quickResumeAfterTimeout;      // the setting that makes timeouts Quick Resume
  bool lidClosed;
};

// Upstream's rule, plus the closed lid.
inline bool isQuickResume(const Inputs& in) {
  return in.sleepScreenIsQuickResume || (in.fromTimeout && in.quickResumeAfterTimeout) || in.lidClosed;
}

}  // namespace lid_sleep
