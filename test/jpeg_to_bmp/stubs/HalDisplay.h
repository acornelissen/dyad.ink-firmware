#pragma once

// Host-test stub: the panel size the cover conversion reads, set by the test.
struct JpegTestDisplay {
  int width = 800;
  int height = 480;
  int getDisplayWidth() const { return width; }
  int getDisplayHeight() const { return height; }
};

inline JpegTestDisplay display;
