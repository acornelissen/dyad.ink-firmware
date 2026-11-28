#pragma once

#include <cstddef>
#include <cstdint>

// dip-q1f.39: the literary clock, a cover layout that tells the time with a
// line from a book. A computer typesets every passage into a cover frame
// (test/dyadink_literary_clock/LiteraryClockPack.cpp) and packs one frame per
// slot of the day into PATH; the device only streams the frame for the local
// time, and wakes at each slot's start for the next one.
//
// The pack, little-endian (docs/dyadink-literary-clock.md):
//   0  "LCLK"
//   4  u16 version, 1 to VERSION
//   6  u16 the step in minutes, dividing the day, at least MIN_STEP_MINUTES
//   8  u16 the slots, 1440 / step
//  10  u16 reserved, 0
//  12  u32 the bytes of a frame: the cover display's
//  16  the frames, slot 0 (from 00:00) first, each the display's rows top first
// and nothing after them.
namespace literary_clock {

constexpr char PATH[] = "/literary_clock.bin";
constexpr uint8_t MAGIC[4] = {'L', 'C', 'L', 'K'};
// The newest version this reads; it reads every earlier one too.
constexpr uint16_t VERSION = 1;
// Each slot is a wake of the main core while the reader is closed: a pack
// with a shorter step is refused, as a bad one is.
constexpr uint16_t MIN_STEP_MINUTES = 15;
constexpr size_t HEADER_BYTES = 16;
constexpr uint32_t MINUTES_PER_DAY = 1440;
constexpr uint32_t SECONDS_PER_DAY = MINUTES_PER_DAY * 60;

struct Header {
  uint16_t version = 0;
  uint16_t step = 0;  // minutes
  uint16_t slots = 0;
  uint16_t reserved = 0;
  uint32_t frameBytes = 0;
};

inline uint16_t u16(const uint8_t* b) { return static_cast<uint16_t>(b[0] | b[1] << 8); }
inline uint32_t u32(const uint8_t* b) {
  return static_cast<uint32_t>(b[0]) | static_cast<uint32_t>(b[1]) << 8 | static_cast<uint32_t>(b[2]) << 16 |
         static_cast<uint32_t>(b[3]) << 24;
}

// The pack is untrusted (a file on a removable card): `bytes` is its start,
// `length` how many were read, `fileSize` its size. True only when every field
// is as the format says (a version this firmware knows, a step of at least
// MIN_STEP_MINUTES), its frames are `frameBytes` each (the display's), and
// the file holds the header and every slot's frame exactly. Sizes are worked
// in 64 bits, so no field can wrap them into a match.
inline bool read(const uint8_t* bytes, const size_t length, const uint64_t fileSize, const uint32_t frameBytes,
                 Header& out) {
  if (!bytes || length < HEADER_BYTES) return false;
  for (size_t i = 0; i < sizeof(MAGIC); ++i) {
    if (bytes[i] != MAGIC[i]) return false;
  }
  Header h;
  h.version = u16(bytes + 4);
  h.step = u16(bytes + 6);
  h.slots = u16(bytes + 8);
  h.reserved = u16(bytes + 10);
  h.frameBytes = u32(bytes + 12);
  if (h.version == 0 || h.version > VERSION) return false;
  if (h.reserved != 0 || frameBytes == 0 || h.frameBytes != frameBytes) return false;
  if (h.step < MIN_STEP_MINUTES || h.step > MINUTES_PER_DAY || MINUTES_PER_DAY % h.step != 0) return false;
  if (h.slots != MINUTES_PER_DAY / h.step) return false;
  if (fileSize != HEADER_BYTES + static_cast<uint64_t>(h.slots) * h.frameBytes) return false;
  out = h;
  return true;
}

// The header for a pack of `step` minutes, as read() takes it.
inline void write(const uint16_t step, const uint32_t frameBytes, uint8_t out[HEADER_BYTES]) {
  const uint16_t slots = static_cast<uint16_t>(step == 0 ? 0 : MINUTES_PER_DAY / step);
  for (size_t i = 0; i < sizeof(MAGIC); ++i) out[i] = MAGIC[i];
  const uint16_t fields[] = {VERSION, step, slots, 0};
  for (int i = 0; i < 4; ++i) {
    out[4 + 2 * i] = static_cast<uint8_t>(fields[i]);
    out[5 + 2 * i] = static_cast<uint8_t>(fields[i] >> 8);
  }
  for (int i = 0; i < 4; ++i) out[12 + i] = static_cast<uint8_t>(frameBytes >> (8 * i));
}

// A wake can come a little early (the sleep timer drifts): this close to a
// slot's start counts as that slot, so 10:14:58 shows 10:15's page.
constexpr uint32_t EARLY_SECONDS = 15;
// FW-19: the frame is written again at least hourly, whatever the step.
constexpr uint32_t MAX_WAIT_SECONDS = 60 * 60;

// The slot to show at `secondOfDay` (local time), for a step read() accepted.
inline uint32_t slotAt(const uint32_t secondOfDay, const uint16_t step) {
  const uint32_t stepSeconds = static_cast<uint32_t>(step) * 60;
  return ((secondOfDay % SECONDS_PER_DAY + EARLY_SECONDS) / stepSeconds) % (MINUTES_PER_DAY / step);
}

// Where slot `slot` (< h.slots) starts in the file. At most 16 + 1440 frames
// of the display, well inside 32 bits.
inline uint32_t frameOffset(const Header& h, const uint32_t slot) {
  return static_cast<uint32_t>(HEADER_BYTES + static_cast<uint64_t>(slot) * h.frameBytes);
}

// Whether `offset` (kept in RTC memory, so noise after a power-on or an
// update) is where a frame of `frameBytes` starts in a pack read() accepts:
// in the largest, at the shortest step. A frame past a smaller pack's end
// reads short and is not shown.
inline bool frameStart(const uint32_t offset, const uint32_t frameBytes) {
  if (frameBytes == 0 || offset < HEADER_BYTES) return false;
  const uint32_t from = offset - static_cast<uint32_t>(HEADER_BYTES);
  return from % frameBytes == 0 && from / frameBytes < MINUTES_PER_DAY / MIN_STEP_MINUTES;
}

// Seconds from `secondOfDay` to the wake for the slot after slotAt()'s: just
// past its start, with the margin cover_date::secondsToMidnight leaves for
// the timer's drift, and never more than MAX_WAIT_SECONDS. Never 0: at least
// EARLY_SECONDS + 1 is left to the next start.
inline uint32_t secondsToNext(const uint32_t secondOfDay, const uint16_t step) {
  const uint32_t stepSeconds = static_cast<uint32_t>(step) * 60;
  const uint32_t s = secondOfDay % SECONDS_PER_DAY;
  const uint32_t nextStart = ((s + EARLY_SECONDS) / stepSeconds + 1) * stepSeconds;
  const uint32_t wait = nextStart - s;
  const uint32_t withMargin = wait + 3 + wait / 128;
  return withMargin < MAX_WAIT_SECONDS ? withMargin : MAX_WAIT_SECONDS;
}

// Whether a wake at `nowUs` (esp_rtc_get_time_us, which runs through deep
// sleep) is the one armed for `dueUs`: the clock's calibration can move a
// little between sleeping and waking, so up to `slackUs` early counts.
inline bool due(const uint64_t nowUs, const uint64_t dueUs, const uint64_t slackUs) { return nowUs + slackUs >= dueUs; }

// A mark already past waits at least this long: a wake that did not take it
// (the lid, the charger, a flat cell switching off) must never come round
// again at once.
constexpr uint64_t PAST_WAIT_US = 60ULL * 1000 * 1000;

// Microseconds to sleep for the frame's next slot: 0 with no mark, the time
// left to `dueUs`, or PAST_WAIT_US once it is past. The caller caps it at the
// hourly wake.
inline uint64_t waitUs(const bool marked, const uint64_t nowUs, const uint64_t dueUs) {
  if (!marked) return 0;
  return dueUs > nowUs ? dueUs - nowUs : PAST_WAIT_US;
}

}  // namespace literary_clock
