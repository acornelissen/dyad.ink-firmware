#include "WakeWord.h"

#if FREEINK_DEVICE_DYADINK

#include <FsHelpers.h>
#include <HalLid.h>
#include <Logging.h>
#include <esp_sleep.h>

#include <new>

#include "CoverDisplay.h"
#include "CoverInfo.h"

namespace wake_word {
namespace {
bool due = false;
}  // namespace

void noteBoot(const std::string& readerPath) {
  const bool sleptDeep = esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED;
  // Only the EPUB reader takes it: a TXT or XTC book would leave it due.
  due = FsHelpers::hasEpubExtension(readerPath) && sleptDeep && halLid.present() && halLid.changedSinceSleep() && !halLid.isClosed() &&
        cover_display::wordOnShow();
  if (due) LOG_INF("WORD", "The lid opened on a word");
}

std::unique_ptr<cover_word::Entry> take() {
  if (!due) return nullptr;
  due = false;
  std::unique_ptr<cover_word::Entry> entry(new (std::nothrow) cover_word::Entry());
  if (!entry || !cover_info::shownWord(*entry)) return nullptr;
  return entry;
}

}  // namespace wake_word

#endif
