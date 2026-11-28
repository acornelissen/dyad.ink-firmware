#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

// Two-handle word selection for button boards: one pair of keys moves the
// selection's first word, another pair its last word.
namespace selectionHandles {

enum class Handle : uint8_t { Start, End };
enum class Kind : uint8_t { Word, Line };

// Indices into the selectable words, start <= end.
struct Range {
  int start = 0;
  int end = 0;
  bool operator==(const Range&) const = default;
};

// Puts `handle` on `target`, clamped to the words. The start never passes the
// end: a handle that meets the other pushes it along, so they share one word.
inline Range moveHandle(Range range, const Handle handle, const int target, const int count) {
  if (count <= 0) return range;
  const int index = std::clamp(target, 0, count - 1);
  if (handle == Handle::Start) {
    range.start = index;
    range.end = std::max(range.end, index);
  } else {
    range.end = index;
    range.start = std::min(range.start, index);
  }
  return range;
}

// Moves `handle` by `delta` words or lines. `lineTarget(index, direction)` is
// the word one line up (-1) or down (+1) from `index`, or -1 past the first or
// last line, where a line step goes to the first or last word.
template <typename LineTarget>
Range step(Range range, const Handle handle, const Kind kind, const int delta, const int count,
           LineTarget&& lineTarget) {
  if (count <= 0 || delta == 0) return range;
  const int direction = delta > 0 ? 1 : -1;
  for (int i = 0; i != delta; i += direction) {
    const int from = handle == Handle::Start ? range.start : range.end;
    int target = from + direction;
    if (kind == Kind::Line) {
      target = lineTarget(from, direction);
      if (target < 0) target = direction > 0 ? count - 1 : 0;
    }
    range = moveHandle(range, handle, target, count);
  }
  return range;
}

// One handle key: a word as it goes down; held past HOLD_MS a line, then a line
// every LINE_MS. A key already down when the screen opened does nothing until
// it is pressed again.
class KeyRepeat {
 public:
  // 500 ms matches the one-cursor screen's repeat delay (WordSelectionInput).
  static constexpr uint32_t HOLD_MS = 500;
  // Faster than a fast refresh (~400 ms): steps taken during one are drawn
  // together, so a held key moves one or two lines a frame.
  static constexpr uint32_t LINE_MS = 250;
  // Catching up after a stalled loop moves at most this many lines at once.
  static constexpr int MAX_LINES_AT_ONCE = 4;

  struct Due {
    Kind kind = Kind::Word;
    int count = 0;
  };

  Due update(const bool pressedNow, const bool held, const uint32_t now) {
    if (pressedNow) {
      armed = true;
      nextLineAt = now + HOLD_MS;
      return {Kind::Word, 1};
    }
    if (!held) armed = false;
    if (!armed) return {};
    int lines = 0;
    while (static_cast<int32_t>(now - nextLineAt) >= 0 && lines < MAX_LINES_AT_ONCE) {
      ++lines;
      nextLineAt += LINE_MS;
    }
    if (lines == MAX_LINES_AT_ONCE) nextLineAt = now + LINE_MS;
    return {Kind::Line, lines};
  }

 private:
  bool armed = false;
  uint32_t nextLineAt = 0;
};

// Steps taken while a frame is still refreshing, applied together in the next
// one. A step in the same handle, kind and direction as the last adds to it,
// so applying the queue gives what applying each step in turn would.
class StepQueue {
 public:
  static constexpr size_t CAPACITY = 16;

  // False when the queue is full and the step was dropped.
  bool add(const Handle handle, const Kind kind, const int delta) {
    if (delta == 0) return true;
    if (size > 0) {
      Entry& last = entries[size - 1];
      if (last.handle == handle && last.kind == kind && (last.delta > 0) == (delta > 0) &&
          std::abs(last.delta + delta) <= MAX_DELTA) {
        last.delta = static_cast<int16_t>(last.delta + delta);
        return true;
      }
    }
    if (size == CAPACITY) return false;
    entries[size++] = Entry{handle, kind, static_cast<int16_t>(std::clamp(delta, -MAX_DELTA, MAX_DELTA))};
    return true;
  }

  bool empty() const { return size == 0; }
  size_t pending() const { return size; }
  void clear() { size = 0; }

  // Applies every queued step in order and empties the queue. `moved` is the
  // handle of the last step, unchanged when there were none.
  template <typename LineTarget>
  Range apply(Range range, const int count, LineTarget&& lineTarget, Handle& moved) {
    for (size_t i = 0; i < size; ++i) {
      range = step(range, entries[i].handle, entries[i].kind, entries[i].delta, count, lineTarget);
      moved = entries[i].handle;
    }
    size = 0;
    return range;
  }

 private:
  static constexpr int MAX_DELTA = INT16_MAX;
  struct Entry {
    Handle handle = Handle::Start;
    Kind kind = Kind::Word;
    int16_t delta = 0;
  };
  std::array<Entry, CAPACITY> entries{};
  size_t size = 0;
};

}  // namespace selectionHandles
