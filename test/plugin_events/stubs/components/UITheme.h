#pragma once

class GfxRenderer;
struct FakeGui {
  void drawPopup(GfxRenderer&, const char*) {}
};
inline FakeGui GUI;
