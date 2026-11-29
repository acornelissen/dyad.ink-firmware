#pragma once

#include "network/WifiRejoinHint.h"

// dip-7cg.75.15: the sleep-time join's rejoin hint, kept through deep sleep in
// RTC memory on dyad.ink. Other boards keep none, so they always scan.
namespace rejoin_hint {

#if FREEINK_DEVICE_DYADINK
// False when no usable hint is kept.
bool load(wifi_rejoin::Hint& out);
void save(const wifi_rejoin::Hint& hint);
void forget();
#else
inline bool load(wifi_rejoin::Hint&) { return false; }
inline void save(const wifi_rejoin::Hint&) {}
inline void forget() {}
#endif

}  // namespace rejoin_hint
