#pragma once

// Host-test stub for FreeInkFont's PSRAM-preferring allocator: plain heap.
#include <cstdlib>

inline void* fiFontMalloc(size_t size) { return std::malloc(size); }
inline void fiFontFree(void* ptr) { std::free(ptr); }
