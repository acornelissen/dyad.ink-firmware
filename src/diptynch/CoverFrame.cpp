#include "CoverFrame.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <new>

namespace cover_frame {
namespace {

template <typename T>
std::unique_ptr<T[]> allocate(const size_t count) {
  return std::unique_ptr<T[]>(new (std::nothrow) T[count]());
}

// Output pixel span [start, end) in source pixels for each of `count` output
// pixels, or start = end = -1 outside the scaled image (letterbox).
void mapSpans(const int count, const int srcCount, const double scale, int16_t* start, int16_t* end) {
  const double scaled = srcCount * scale;
  const double offset = (count - scaled) / 2;
  for (int i = 0; i < count; ++i) {
    if (i + 0.5 < offset || i + 0.5 >= offset + scaled) {
      start[i] = end[i] = -1;
      continue;
    }
    int s = static_cast<int>(std::floor((i - offset) / scale));
    int e = static_cast<int>(std::floor((i + 1 - offset) / scale));
    s = std::clamp(s, 0, srcCount - 1);
    e = std::clamp(e, s + 1, srcCount);
    start[i] = static_cast<int16_t>(s);
    end[i] = static_cast<int16_t>(e);
  }
}

}  // namespace

bool render(const int srcWidth, const int srcHeight, const Fit fit, const RowSource& source, const RowSink& sink) {
  if (srcWidth < 1 || srcHeight < 1 || srcWidth > 4096 || srcHeight > 4096) return false;
  const double scaleX = static_cast<double>(WIDTH) / srcWidth;
  const double scaleY = static_cast<double>(HEIGHT) / srcHeight;
  const double scale = fit == Fit::Fill ? std::max(scaleX, scaleY) : std::min(scaleX, scaleY);

  auto colStart = allocate<int16_t>(WIDTH), colEnd = allocate<int16_t>(WIDTH);
  auto rowStart = allocate<int16_t>(HEIGHT), rowEnd = allocate<int16_t>(HEIGHT);
  auto gray = allocate<uint8_t>(srcWidth);
  auto prefix = allocate<uint32_t>(srcWidth + 1);
  auto sum = allocate<uint32_t>(WIDTH);
  auto errCur = allocate<int>(WIDTH + 2), errNext = allocate<int>(WIDTH + 2);
  auto packed = allocate<uint8_t>(ROW_BYTES);
  if (!colStart || !colEnd || !rowStart || !rowEnd || !gray || !prefix || !sum || !errCur || !errNext || !packed) {
    return false;
  }
  mapSpans(WIDTH, srcWidth, scale, colStart.get(), colEnd.get());
  mapSpans(HEIGHT, srcHeight, scale, rowStart.get(), rowEnd.get());

  for (int y = 0; y < HEIGHT; ++y) {
    // Box-average the source rows behind this output row, column by column.
    const bool inside = rowStart[y] >= 0;
    if (inside) {
      std::fill(sum.get(), sum.get() + WIDTH, 0u);
      for (int sy = rowStart[y]; sy < rowEnd[y]; ++sy) {
        if (!source(sy, gray.get())) return false;
        prefix[0] = 0;
        for (int sx = 0; sx < srcWidth; ++sx) prefix[sx + 1] = prefix[sx] + gray[sx];
        for (int x = 0; x < WIDTH; ++x) {
          if (colStart[x] >= 0) sum[x] += prefix[colEnd[x]] - prefix[colStart[x]];
        }
      }
    }
    std::memset(packed.get(), 0, ROW_BYTES);
    std::fill(errNext.get(), errNext.get() + WIDTH + 2, 0);
    for (int x = 0; x < WIDTH; ++x) {
      int lum = 255;  // letterbox
      if (inside && colStart[x] >= 0) {
        const uint32_t area = static_cast<uint32_t>(rowEnd[y] - rowStart[y]) * (colEnd[x] - colStart[x]);
        lum = static_cast<int>(sum[x] / area);
      }
      // Floyd-Steinberg: 7/16 right, 3/16 below-left, 5/16 below, 1/16 below-right.
      const int value = lum + errCur[x + 1];
      const bool isWhite = value >= 128;
      const int error = value - (isWhite ? 255 : 0);
      errCur[x + 2] += error * 7 / 16;
      errNext[x] += error * 3 / 16;
      errNext[x + 1] += error * 5 / 16;
      errNext[x + 2] += error / 16;
      if (isWhite) packed[x / 8] |= static_cast<uint8_t>(0x80u >> (x % 8));
    }
    std::swap(errCur, errNext);
    if (!sink(y, packed.get())) return false;
  }
  return true;
}

}  // namespace cover_frame
