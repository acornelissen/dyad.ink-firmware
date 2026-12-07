#pragma once

#include "QueuedTurns.h"

// splitQueuedForwardTurns() for turns of `pagesPerTurn` pages each, as in a
// two-page spread: page and pageCount are converted to turns first.
constexpr QueuedForwardTurns splitQueuedForwardTurnsBy(const int pagesPerTurn, const int queued,
                                                       const bool morePagesFollow, const int page,
                                                       const int pageCount) {
  return splitQueuedForwardTurns(queued, morePagesFollow, page / pagesPerTurn,
                                 (pageCount + pagesPerTurn - 1) / pagesPerTurn);
}
