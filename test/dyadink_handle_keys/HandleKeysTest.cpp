// dip-q1f.28: the selection handles' keys follow the reader's physical edges.
#include <gtest/gtest.h>

#include "dyadink/HandleKeys.h"

namespace {
// MappedInputManager's names for the four page keys. Upright, Up and Down are
// the left edge's (upper, lower), Left and Right the right edge's.
enum class Button { Up, Down, Left, Right };
struct Keys {
  Button startPrevious, startNext, endPrevious, endNext;
};

// Where a named key sits, the reader held upright or upside down.
struct Place {
  bool leftEdge;
  bool upper;
};
Place placeOf(const Button b, const bool upsideDown) {
  Place p{b == Button::Up || b == Button::Down, b == Button::Up || b == Button::Left};
  if (upsideDown) p = Place{!p.leftEdge, !p.upper};
  return p;
}
}  // namespace

TEST(HandleKeys, TheStartIsOnTheLeftEdgeAndUpperKeysGoBack) {
  for (const bool upsideDown : {false, true}) {
    const Keys k = handle_keys::forOrientation<Keys, Button>(upsideDown);
    EXPECT_TRUE(placeOf(k.startPrevious, upsideDown).leftEdge) << upsideDown;
    EXPECT_TRUE(placeOf(k.startNext, upsideDown).leftEdge) << upsideDown;
    EXPECT_FALSE(placeOf(k.endPrevious, upsideDown).leftEdge) << upsideDown;
    EXPECT_FALSE(placeOf(k.endNext, upsideDown).leftEdge) << upsideDown;
    EXPECT_TRUE(placeOf(k.startPrevious, upsideDown).upper) << upsideDown;
    EXPECT_FALSE(placeOf(k.startNext, upsideDown).upper) << upsideDown;
    EXPECT_TRUE(placeOf(k.endPrevious, upsideDown).upper) << upsideDown;
    EXPECT_FALSE(placeOf(k.endNext, upsideDown).upper) << upsideDown;
  }
}

TEST(HandleKeys, UprightIsTheKeysByName) {
  const Keys k = handle_keys::forOrientation<Keys, Button>(false);
  EXPECT_EQ(k.startPrevious, Button::Up);
  EXPECT_EQ(k.startNext, Button::Down);
  EXPECT_EQ(k.endPrevious, Button::Left);
  EXPECT_EQ(k.endNext, Button::Right);
}
