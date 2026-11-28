// dip-q1f.39: the literary clock's pack, and the slot the cover shows.
#include <gtest/gtest.h>

#include <cstring>
#include <vector>

#include "dyadink/CoverFrame.h"
#include "dyadink/LiteraryClock.h"

namespace {
using literary_clock::HEADER_BYTES;
constexpr uint32_t FRAME = cover_frame::FRAME_BYTES;

struct Pack {
  uint8_t bytes[HEADER_BYTES];
  uint64_t size;
};

Pack pack(const uint16_t step) {
  Pack p{};
  literary_clock::write(step, FRAME, p.bytes);
  p.size = HEADER_BYTES + static_cast<uint64_t>(literary_clock::MINUTES_PER_DAY / step) * FRAME;
  return p;
}

bool accepted(const Pack& p, const uint32_t frameBytes = FRAME) {
  literary_clock::Header h;
  return literary_clock::read(p.bytes, HEADER_BYTES, p.size, frameBytes, h);
}

void put16(Pack& p, const int at, const uint16_t v) {
  p.bytes[at] = static_cast<uint8_t>(v);
  p.bytes[at + 1] = static_cast<uint8_t>(v >> 8);
}

void put32(Pack& p, const int at, const uint32_t v) {
  for (int i = 0; i < 4; ++i) p.bytes[at + i] = static_cast<uint8_t>(v >> (8 * i));
}

uint32_t at(const int h, const int m, const int s = 0) { return static_cast<uint32_t>(h * 3600 + m * 60 + s); }
}  // namespace

TEST(LiteraryClockPack, WrittenHeaderReadsBack) {
  const Pack p = pack(15);
  literary_clock::Header h;
  ASSERT_TRUE(literary_clock::read(p.bytes, HEADER_BYTES, p.size, FRAME, h));
  EXPECT_EQ(h.version, literary_clock::VERSION);
  EXPECT_EQ(h.step, 15);
  EXPECT_EQ(h.slots, 96);
  EXPECT_EQ(h.frameBytes, FRAME);
  EXPECT_EQ(p.size, 16u + 96u * 22512u);  // about 2.2 MB
}

TEST(LiteraryClockPack, EveryStepThatDividesTheDayFromAQuarterHour) {
  EXPECT_EQ(literary_clock::MIN_STEP_MINUTES, 15);
  for (uint16_t step = 1; step <= 1440; ++step) {
    if (1440 % step != 0) continue;
    EXPECT_EQ(accepted(pack(step)), step >= literary_clock::MIN_STEP_MINUTES) << step;
  }
}

TEST(LiteraryClockPack, ShorterStepsAreRefusedAsABadPackIs) {
  for (const uint16_t step : {1, 5, 10, 12}) EXPECT_FALSE(accepted(pack(step))) << step;
  EXPECT_TRUE(accepted(pack(15)));
}

TEST(LiteraryClockPack, EveryVersionUpToItsOwn) {
  for (uint16_t version = 1; version <= literary_clock::VERSION; ++version) {
    Pack p = pack(15);
    put16(p, 4, version);
    EXPECT_TRUE(accepted(p)) << version;
  }
  Pack newer = pack(15);
  put16(newer, 4, literary_clock::VERSION + 1);
  EXPECT_FALSE(accepted(newer));
}

TEST(LiteraryClockPack, StepThatDoesNotDivideTheDay) {
  for (const uint16_t step : {7, 11, 25, 50, 1441, 0xFFFF}) {
    Pack p = pack(15);
    put16(p, 6, step);
    put16(p, 8, static_cast<uint16_t>(1440 / step));  // the slots as a writer that rounds down would give
    p.size = HEADER_BYTES + static_cast<uint64_t>(1440 / step) * FRAME;
    EXPECT_FALSE(accepted(p)) << step;
  }
}

TEST(LiteraryClockPack, EachFieldWrongInTurn) {
  {
    Pack p = pack(15);
    p.bytes[0] = 'X';
    EXPECT_FALSE(accepted(p)) << "magic";
  }
  {
    Pack p = pack(15);
    p.bytes[3] = 'k';
    EXPECT_FALSE(accepted(p)) << "magic, last byte";
  }
  for (const uint16_t version : {0, 2, 0x0100}) {
    Pack p = pack(15);
    put16(p, 4, version);
    EXPECT_FALSE(accepted(p)) << "version " << version;
  }
  {
    Pack p = pack(15);
    put16(p, 6, 0);
    EXPECT_FALSE(accepted(p)) << "step 0";
  }
  {
    Pack p = pack(15);
    put16(p, 6, 5);  // slots and size still a 15 minute pack's
    EXPECT_FALSE(accepted(p)) << "step against slots";
  }
  for (const uint16_t slots : {0, 95, 97, 288}) {
    Pack p = pack(15);
    put16(p, 8, slots);
    EXPECT_FALSE(accepted(p)) << "slots " << slots;
  }
  {
    Pack p = pack(15);
    put16(p, 8, 288);
    p.size = HEADER_BYTES + 288ull * FRAME;  // a size that agrees with the wrong count
    EXPECT_FALSE(accepted(p)) << "slots that do not cover the day at the step";
  }
  {
    Pack p = pack(15);
    put16(p, 10, 1);
    EXPECT_FALSE(accepted(p)) << "reserved";
  }
  for (const uint32_t frame : {0u, FRAME - 1, FRAME + 1, FRAME * 2}) {
    Pack p = pack(15);
    put32(p, 12, frame);
    p.size = HEADER_BYTES + 96ull * frame;
    EXPECT_FALSE(accepted(p)) << "frame bytes " << frame;
  }
  for (const int64_t off : {int64_t{-1}, int64_t{1}, -static_cast<int64_t>(FRAME), static_cast<int64_t>(FRAME)}) {
    Pack p = pack(15);
    p.size = static_cast<uint64_t>(static_cast<int64_t>(p.size) + off);
    EXPECT_FALSE(accepted(p)) << "file size off by " << off;
  }
  {
    Pack p = pack(15);
    literary_clock::Header h;
    EXPECT_FALSE(literary_clock::read(p.bytes, HEADER_BYTES - 1, p.size, FRAME, h)) << "short read";
    EXPECT_FALSE(literary_clock::read(nullptr, HEADER_BYTES, p.size, FRAME, h)) << "no bytes";
  }
}

TEST(LiteraryClockPack, SizesThatWouldWrapThirtyTwoBits) {
  // A frame size the caller expects (any) whose 96 frames wrap 32 bits back to
  // a small number: the file's real size must not be matched modulo 2^32.
  constexpr uint32_t HUGE_FRAME = 0x80000000u;
  Pack p = pack(15);
  put32(p, 12, HUGE_FRAME);
  p.size = static_cast<uint32_t>(HEADER_BYTES + 96u * HUGE_FRAME);  // wraps to 16
  EXPECT_EQ(p.size, HEADER_BYTES);
  EXPECT_FALSE(accepted(p, HUGE_FRAME));
  p.size = HEADER_BYTES + 96ull * HUGE_FRAME;  // the true size, over 4 GB
  EXPECT_TRUE(accepted(p, HUGE_FRAME));
  // Frames just over 2^32 / 96: the 96 of them wrap to 32 bytes.
  constexpr uint32_t WRAPPING = 44739243u;
  Pack q = pack(15);
  put32(q, 12, WRAPPING);
  q.size = static_cast<uint32_t>(HEADER_BYTES + 96u * WRAPPING);
  EXPECT_EQ(q.size, HEADER_BYTES + 32);
  EXPECT_FALSE(accepted(q, WRAPPING));
}

TEST(LiteraryClockPack, FailedReadLeavesTheHeaderAlone) {
  Pack p = pack(15);
  p.bytes[0] = 0;
  literary_clock::Header h;
  h.step = 42;
  EXPECT_FALSE(literary_clock::read(p.bytes, HEADER_BYTES, p.size, FRAME, h));
  EXPECT_EQ(h.step, 42);
}

TEST(LiteraryClockPack, FrameOffsets) {
  literary_clock::Header h;
  const Pack p = pack(15);
  ASSERT_TRUE(literary_clock::read(p.bytes, HEADER_BYTES, p.size, FRAME, h));
  EXPECT_EQ(literary_clock::frameOffset(h, 0), 16u);
  EXPECT_EQ(literary_clock::frameOffset(h, 1), 16u + FRAME);
  EXPECT_EQ(literary_clock::frameOffset(h, 95) + FRAME, p.size);  // the last frame ends the file
  const Pack hourly = pack(60);
  ASSERT_TRUE(literary_clock::read(hourly.bytes, HEADER_BYTES, hourly.size, FRAME, h));
  EXPECT_EQ(static_cast<uint64_t>(literary_clock::frameOffset(h, 23)) + FRAME, hourly.size);
}

TEST(LiteraryClockPack, FrameStartsKeptInRtcMemory) {
  literary_clock::Header h;
  const Pack p = pack(15);
  ASSERT_TRUE(literary_clock::read(p.bytes, HEADER_BYTES, p.size, FRAME, h));
  for (uint32_t slot = 0; slot < 96; ++slot) {
    EXPECT_TRUE(literary_clock::frameStart(literary_clock::frameOffset(h, slot), FRAME)) << slot;
  }
  EXPECT_FALSE(literary_clock::frameStart(0, FRAME));                // the header
  EXPECT_FALSE(literary_clock::frameStart(15, FRAME));               // inside it
  EXPECT_FALSE(literary_clock::frameStart(16 + 1, FRAME));           // inside a frame
  EXPECT_FALSE(literary_clock::frameStart(16 + FRAME - 1, FRAME));   // just short of the next
  EXPECT_FALSE(literary_clock::frameStart(16 + 96 * FRAME, FRAME));  // past the largest pack
  EXPECT_FALSE(literary_clock::frameStart(0xFFFFFFFFu, FRAME));      // noise
  EXPECT_FALSE(literary_clock::frameStart(16, 0));                   // no frame size
}

TEST(LiteraryClockSlot, BoundariesAndOneSecondEitherSide) {
  for (const uint16_t step : {1, 5, 15, 30, 60}) {
    const uint32_t slots = 1440 / step;
    for (uint32_t slot = 0; slot < slots; ++slot) {
      const uint32_t start = slot * step * 60;
      EXPECT_EQ(literary_clock::slotAt(start, step), slot) << step << " at " << start;
      EXPECT_EQ(literary_clock::slotAt(start + 1, step), slot) << step << " after " << start;
      // A second before a start is that slot's already: a wake come early.
      EXPECT_EQ(literary_clock::slotAt(start + 86400 - 1, step), slot) << step << " before " << start;
      // Further back than the early margin is still the slot before.
      EXPECT_EQ(literary_clock::slotAt(start + 86400 - literary_clock::EARLY_SECONDS - 1, step),
                (slot + slots - 1) % slots)
          << step << " well before " << start;
    }
  }
}

TEST(LiteraryClockSlot, QuarterHours) {
  EXPECT_EQ(literary_clock::slotAt(at(10, 0), 15), 40u);
  EXPECT_EQ(literary_clock::slotAt(at(10, 14, 30), 15), 40u);
  EXPECT_EQ(literary_clock::slotAt(at(10, 14, 58), 15), 41u);  // not 10:00's for another quarter hour
  EXPECT_EQ(literary_clock::slotAt(at(10, 15), 15), 41u);
  EXPECT_EQ(literary_clock::slotAt(at(10, 29, 59), 15), 42u);
}

TEST(LiteraryClockSlot, Midnight) {
  for (const uint16_t step : {1, 5, 15, 30, 60, 1440}) {
    EXPECT_EQ(literary_clock::slotAt(0, step), 0u) << step;
    EXPECT_EQ(literary_clock::slotAt(86399, step), 0u) << step;  // early for midnight
    EXPECT_EQ(literary_clock::slotAt(86400 - literary_clock::EARLY_SECONDS - 1, step), 1440u / step - 1) << step;
    EXPECT_EQ(literary_clock::slotAt(86400, step), 0u) << step;  // a whole day wraps
  }
}

TEST(LiteraryClockWake, NeverZeroNeverOverAnHour) {
  for (const uint16_t step : {1, 2, 5, 15, 30, 60, 120, 1440}) {
    for (uint32_t s = 0; s < 86400; ++s) {
      const uint32_t wait = literary_clock::secondsToNext(s, step);
      ASSERT_GT(wait, literary_clock::EARLY_SECONDS) << step << " at " << s;
      ASSERT_LE(wait, literary_clock::MAX_WAIT_SECONDS) << step << " at " << s;
    }
  }
}

TEST(LiteraryClockWake, LandsJustPastTheNextSlotsStart) {
  for (const uint16_t step : {1, 5, 15, 30, 60}) {
    const uint32_t stepSeconds = step * 60u;
    for (uint32_t s = 0; s < 86400; s += 7) {
      const uint32_t wait = literary_clock::secondsToNext(s, step);
      const uint32_t wake = s + wait;
      const uint32_t next = (literary_clock::slotAt(s, step) + 1) % (1440 / step);
      // The wake finds the next slot and has not overslept into the one after.
      EXPECT_EQ(literary_clock::slotAt(wake, step), next) << step << " at " << s;
      // The hour's cap can bring the wake forward, into the early margin.
      if (wait == literary_clock::MAX_WAIT_SECONDS) continue;
      // Just past the start, by the drift margin: a timer a few seconds fast
      // still finds the next slot.
      const uint32_t past = wake % stepSeconds;
      EXPECT_GE(past, 3u) << step << " at " << s;
      EXPECT_LE(past, 3 + (stepSeconds + literary_clock::EARLY_SECONDS) / 128) << step << " at " << s;
      EXPECT_EQ(literary_clock::slotAt(wake - 5, step), next) << step << " at " << s;
    }
  }
}

TEST(LiteraryClockWake, Examples) {
  EXPECT_EQ(literary_clock::secondsToNext(at(10, 0), 15), 900u + 3 + 900 / 128);
  EXPECT_EQ(literary_clock::secondsToNext(at(10, 14, 58), 15), 902u + 3 + 902 / 128);  // to 10:30
  EXPECT_EQ(literary_clock::secondsToNext(at(23, 59, 30), 1), 30u + 3);                // to midnight
  EXPECT_EQ(literary_clock::secondsToNext(at(23, 50), 60), 600u + 3 + 600 / 128);
  // A step longer than the hour still rewrites hourly (FW-19).
  EXPECT_EQ(literary_clock::secondsToNext(at(1, 0), 120), 3600u);
  EXPECT_EQ(literary_clock::secondsToNext(at(1, 0), 1440), 3600u);
}

TEST(LiteraryClockWake, WaitForTheNextSlot) {
  constexpr uint64_t S = 1000000;
  EXPECT_EQ(literary_clock::waitUs(false, 100 * S, 200 * S), 0u) << "no mark";
  EXPECT_EQ(literary_clock::waitUs(true, 100 * S, 130 * S), 30 * S) << "ahead";
  EXPECT_EQ(literary_clock::waitUs(true, 100 * S, 100 * S + 1), 1u) << "just ahead";
  EXPECT_EQ(literary_clock::waitUs(true, 0, 1000000 * S), 1000000 * S) << "far ahead: the caller caps it";
  // Past (a wake that did not take it): never a fast loop.
  EXPECT_EQ(literary_clock::waitUs(true, 100 * S, 100 * S), literary_clock::PAST_WAIT_US) << "at it";
  EXPECT_EQ(literary_clock::waitUs(true, 100 * S, 99 * S), literary_clock::PAST_WAIT_US) << "a second past";
  EXPECT_EQ(literary_clock::waitUs(true, 1000000 * S, 0), literary_clock::PAST_WAIT_US) << "long past";
  EXPECT_EQ(literary_clock::PAST_WAIT_US, 60 * S);
}

TEST(LiteraryClockWake, DueWithSlack) {
  constexpr uint64_t S = 1000000;
  EXPECT_TRUE(literary_clock::due(100 * S, 100 * S, 60 * S));
  EXPECT_TRUE(literary_clock::due(101 * S, 100 * S, 60 * S));
  EXPECT_TRUE(literary_clock::due(40 * S, 100 * S, 60 * S));
  EXPECT_FALSE(literary_clock::due(40 * S - 1, 100 * S, 60 * S));
  EXPECT_FALSE(literary_clock::due(0, 100 * S, 60 * S));
}
