#pragma once

#include <cstdint>

// dip-7cg.70: reads the RV-3032's temperature once a minute and sets both
// panels' fast refresh to match (ColdRefreshPolicy.h). Call from loop().
namespace cold_refresh {

#if FREEINK_DEVICE_DYADINK
void poll();
// The last reading and the state it set, for the bench; false before one.
bool last(int8_t& celsius, bool& cold);
#if DYADINK_BENCH
// Bench only (dip-7t5): 1 forces the stock fast refresh (loads the temperature),
// 0 the shortcut, -1 back to following the temperature. Applies at the next poll.
void force(int8_t mode);
#endif
#else
inline void poll() {}
#endif

}  // namespace cold_refresh
