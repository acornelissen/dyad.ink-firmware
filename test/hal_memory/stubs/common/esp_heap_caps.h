#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>

constexpr uint32_t MALLOC_CAP_DEFAULT = 1;
constexpr uint32_t MALLOC_CAP_SPIRAM = 2;
constexpr uint32_t MALLOC_CAP_INTERNAL = 4;
constexpr uint32_t MALLOC_CAP_8BIT = 8;

// Host-test heap: the test sets each pool's figures. MALLOC_CAP_DEFAULT reads
// both pools, as on a build that adds PSRAM to malloc; any other set without
// MALLOC_CAP_SPIRAM reads the internal pool.
namespace fakeheap {
struct Pool {
  size_t freeBytes;
  size_t totalBytes;
  size_t minFreeBytes;
  size_t largestBlockBytes;
};
inline Pool internal{};
inline Pool psram{};
inline Pool poolFor(const uint32_t caps) {
  if (caps == MALLOC_CAP_DEFAULT) {
    return {
        internal.freeBytes + psram.freeBytes, internal.totalBytes + psram.totalBytes,
        internal.minFreeBytes + psram.minFreeBytes,
        internal.largestBlockBytes > psram.largestBlockBytes ? internal.largestBlockBytes : psram.largestBlockBytes};
  }
  return (caps & MALLOC_CAP_SPIRAM) ? psram : internal;
}
}  // namespace fakeheap

inline void* heap_caps_malloc(size_t size, uint32_t) { return std::malloc(size); }
inline void heap_caps_free(void* ptr) { std::free(ptr); }
inline size_t heap_caps_get_free_size(uint32_t caps) { return fakeheap::poolFor(caps).freeBytes; }
inline size_t heap_caps_get_total_size(uint32_t caps) { return fakeheap::poolFor(caps).totalBytes; }
inline size_t heap_caps_get_minimum_free_size(uint32_t caps) { return fakeheap::poolFor(caps).minFreeBytes; }
inline size_t heap_caps_get_largest_free_block(uint32_t caps) { return fakeheap::poolFor(caps).largestBlockBytes; }
