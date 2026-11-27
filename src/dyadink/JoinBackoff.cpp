#include "JoinBackoff.h"

#if FREEINK_DEVICE_DYADINK

#include <esp_attr.h>

namespace join_backoff {
namespace {
constexpr uint32_t MAGIC = 0x4A424B46;  // "JBKF"
RTC_NOINIT_ATTR uint32_t stateMagic;
RTC_NOINIT_ATTR State state;

State& current() {
  if (stateMagic != MAGIC) {
    state = {};
    stateMagic = MAGIC;
  }
  return state;
}
}  // namespace

bool shouldTry() { return shouldTry(current()); }

void noteResult(const bool joined) { noteResult(current(), joined); }

}  // namespace join_backoff

#endif
