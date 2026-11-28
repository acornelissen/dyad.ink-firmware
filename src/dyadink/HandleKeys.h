#pragma once

// dip-q1f.28: which keys move the two handles of a selection. The keys on
// the reader's left edge move its first word and those on the right its
// last, each edge's upper key going back (spec ERG-01: PREV above NEXT on
// both edges). By name, Up and Down are the left edge's keys and Left and
// Right the right edge's; turned upside down the two pairs change edges and
// each pair's upper key is its NEXT (Albert, 2026-11-28: the start follows
// the physical left).
namespace handle_keys {

// `Keys` is ClipSelectionActivity::HandleKeys (startPrevious, startNext,
// endPrevious, endNext), `Button` MappedInputManager::Button.
template <typename Keys, typename Button>
constexpr Keys forOrientation(const bool upsideDown) {
  if (upsideDown) return Keys{Button::Right, Button::Left, Button::Down, Button::Up};
  return Keys{Button::Up, Button::Down, Button::Left, Button::Right};
}

}  // namespace handle_keys
