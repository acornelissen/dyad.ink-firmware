#include "RejoinHint.h"

#if FREEINK_DEVICE_DYADINK

#include <esp_attr.h>

namespace rejoin_hint {
namespace {
constexpr uint32_t MAGIC = 0x524A4E48;  // "RJNH"
RTC_NOINIT_ATTR uint32_t hintMagic;
RTC_NOINIT_ATTR wifi_rejoin::Hint kept;
}  // namespace

bool load(wifi_rejoin::Hint& out) {
  if (hintMagic != MAGIC || !wifi_rejoin::usable(kept)) return false;
  out = kept;
  return true;
}

void save(const wifi_rejoin::Hint& hint) {
  kept = hint;
  hintMagic = MAGIC;
}

void forget() {
  hintMagic = 0;
  kept = {};
}

}  // namespace rejoin_hint

#endif
