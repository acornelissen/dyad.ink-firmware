#pragma once

#include <cstdint>

// Rev B: panel B has its own reset, on GPIO48. After a sleep its SSD1677 is in
// deep sleep, where it holds BUSY high and only a reset wakes it, so it has to
// be reset before BUSY can tell whether half B is there. On Rev A panel A's
// reset has already done both.
namespace panel_b_reset {

enum class Result { Ready, HeldLow, NoAnswer };

// How long BUSY may stay high after the reset; the controller needs about 10 ms.
constexpr int ANSWER_MS = 50;

// `Io`: resetIsHigh() reads the reset line, pulled up and not driven; pulse()
// drives it low, then high; busyIsHigh() reads BUSY, pulled up; waitMs(n).
template <typename Io>
Result wake(Io& io) {
  // Half B's 100k holds the line high. Rev A has its card detect switch on this
  // pin, closed to GND with a card in: driving it high would short the output.
  if (!io.resetIsHigh()) return Result::HeldLow;
  io.pulse();
  for (int ms = 0; ms < ANSWER_MS; ++ms) {
    if (!io.busyIsHigh()) return Result::Ready;
    io.waitMs(1);
  }
  return Result::NoAnswer;
}

}  // namespace panel_b_reset
