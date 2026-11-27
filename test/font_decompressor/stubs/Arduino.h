#pragma once

// Host-test stub: FontDecompressor only reads the clocks for its stats.
#include <cstdint>
#include <cstring>

inline uint32_t millis() { return 0; }
inline uint32_t micros() { return 0; }
