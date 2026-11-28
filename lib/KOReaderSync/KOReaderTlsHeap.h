#pragma once

#include <HalMemory.h>

#include <cstddef>

// Preflight margins for one KOSync TLS request, not a guarantee that a
// handshake will fit: a free-space floor, and room for a full TLS record when
// the server does not negotiate our smaller record limit.
constexpr size_t KOSYNC_TLS_MIN_FREE = 35000;
constexpr size_t KOSYNC_TLS_MIN_BLOCK = 20000;

// True when the heap looks able to take a TLS handshake. wolfSSL allocates
// through malloc, so the record buffer goes where heapFor() says, but its
// small blocks and lwIP's buffers stay in internal RAM: the floor is internal.
inline bool kosyncTlsHeapFits() {
  return HalMemory::getInternalHeap().freeBytes >= KOSYNC_TLS_MIN_FREE &&
         HalMemory::heapFor(KOSYNC_TLS_MIN_BLOCK).largestBlockBytes >= KOSYNC_TLS_MIN_BLOCK;
}
