#pragma once

#include <cstdint>
#include <cstring>

// dip-q1f.26: a page made small for the contact sheet. The page is drawn at
// full size, as the reader draws it, into a 1-bit frame in the panel's own
// layout; each SCALE x SCALE block of it becomes one pixel, its share of ink
// darkened by GAIN and ordered-dithered to black or white. Text lines come
// out as grey bars, headings and pictures darker, margins white.
namespace thumbnail {

// Body text inks about a third of each block its lines cross: doubled, a line
// reads as a mid grey bar rather than a faint one.
constexpr int GAIN = 2;

// A frame as GfxRenderer draws it: rows of `widthBytes`, most significant bit
// first, a 0 bit for ink; `panelWidth` x `panelHeight` in the panel's own
// (landscape) layout. `inverted`: drawn in PortraitInverted, else Portrait.
struct Frame {
  const uint8_t* bits = nullptr;
  int widthBytes = 0;
  int panelWidth = 0;
  int panelHeight = 0;
  bool inverted = false;
};

// Whether the page's pixel (x, y), in portrait coordinates, is ink. The
// mapping is GfxRenderer's rotateCoordinates() for the two portrait ways up.
inline bool inkAt(const Frame& f, const int x, const int y) {
  const int px = f.inverted ? f.panelWidth - 1 - y : y;
  const int py = f.inverted ? x : f.panelHeight - 1 - x;
  return (f.bits[py * f.widthBytes + px / 8] & (0x80 >> (px % 8))) == 0;
}

// 4 x 4 ordered dither thresholds, 0 to 15.
constexpr uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

// Whether a thumbnail pixel at (x, y) with `ink` of `area` source pixels
// inked shows black: its darkened share is over the dither's threshold.
constexpr bool dark(const int ink, const int area, const int x, const int y) {
  // ink * GAIN / area > (2 * b + 1) / 32, in whole numbers.
  return ink * GAIN * 32 > (2 * BAYER[y & 3][x & 3] + 1) * area;
}

// Bytes in one row of a `width`-pixel thumbnail.
constexpr int rowBytes(const int width) { return (width + 7) / 8; }

// The `pageW` x `pageH` portrait page at 1/`scale` into `out`: rows of
// rowBytes(pageW / scale), most significant bit first, a 1 bit for ink.
inline void downsample(const Frame& f, const int pageW, const int pageH, const int scale, uint8_t* const out) {
  const int w = pageW / scale;
  const int h = pageH / scale;
  const int stride = rowBytes(w);
  const int area = scale * scale;
  memset(out, 0, static_cast<size_t>(stride) * h);
  for (int ty = 0; ty < h; ++ty) {
    for (int tx = 0; tx < w; ++tx) {
      int ink = 0;
      for (int dy = 0; dy < scale; ++dy) {
        for (int dx = 0; dx < scale; ++dx) ink += inkAt(f, tx * scale + dx, ty * scale + dy);
      }
      if (ink > 0 && dark(ink, area, tx, ty)) out[ty * stride + tx / 8] |= static_cast<uint8_t>(0x80 >> (tx % 8));
    }
  }
}

// Whether thumbnail pixel (x, y) of `bits` (as downsample() writes) is ink.
constexpr bool thumbInk(const uint8_t* const bits, const int width, const int x, const int y) {
  return (bits[y * rowBytes(width) + x / 8] & (0x80 >> (x % 8))) != 0;
}

}  // namespace thumbnail
