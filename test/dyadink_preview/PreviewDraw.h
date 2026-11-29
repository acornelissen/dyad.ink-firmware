#pragma once

// Host preview helpers shared by the dyad.ink preview programs (jacket, and
// the ones that follow it): a PNG writer, the firmware's compressed Noto Sans
// glyph groups inflated on the host, and GfxRenderer::drawText's loop in BW
// mode (kerning, ligatures, combining marks; any non-white value is ink).
// No product logic: sizes are parameters, the font and the pixel sink are
// passed in. Not a test; needs zlib. Include it in ONE file per program:
// that file defines tinflate's checksum hooks (the preview never calls the
// checksummed entry point, but tinflate.c links them).
#include <EpdFont.h>
#include <InflateReader.h>
#include <Utf8.h>
#include <zlib.h>

#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

extern "C" uint32_t uzlib_adler32(const void*, unsigned int, const uint32_t prev) { return prev; }
extern "C" uint32_t uzlib_crc32(const void*, unsigned int, const uint32_t crc) { return crc; }

namespace preview {

// A built-in compressed face with its glyph groups inflated on first use.
struct Face {
  const EpdFontData* data;
  EpdFont font;
  std::map<uint16_t, std::vector<uint8_t>> groups;
  explicit Face(const EpdFontData* fontData) : data(fontData), font(fontData) {}
};

// A glyph's 2-bit rows, byte-aligned, as FontDecompressor keeps a group.
inline const uint8_t* glyphRows(Face& face, const uint32_t index) {
  const EpdFontData* data = face.data;
  if (!data->groups) return nullptr;  // every built-in face is compressed
  for (uint16_t g = 0; g < data->groupCount; ++g) {
    const EpdFontGroup& group = data->groups[g];
    if (index < group.firstGlyphIndex || index >= group.firstGlyphIndex + group.glyphCount) continue;
    auto& bytes = face.groups[g];
    if (bytes.empty()) {
      bytes.resize(group.uncompressedSize);
      InflateReader reader;
      reader.init(false);
      reader.setSource(&data->bitmap[group.compressedOffset], group.compressedSize);
      if (!reader.read(bytes.data(), bytes.size())) return nullptr;
    }
    uint32_t offset = 0;
    for (uint32_t i = group.firstGlyphIndex; i < index; ++i) {
      EpdGlyph scratch;
      const EpdGlyph& g2 = data->glyphAt(i, scratch);
      if (g2.width > 0 && g2.height > 0) offset += ((g2.width + 3) / 4) * g2.height;
    }
    return bytes.data() + offset;
  }
  return nullptr;
}

// Pixel sinks for the drawing below: each is a callable plot(x, y) that puts
// ink at a pixel and ignores pixels outside w x h.
//
// One byte per pixel, 1 = ink.
using Image = std::vector<uint8_t>;
inline Image blankImage(const int w, const int h) { return Image(static_cast<size_t>(w) * h, 0); }
inline auto plotImage(Image& image, const int w, const int h) {
  return [&image, w, h](const int x, const int y) {
    if (x >= 0 && y >= 0 && x < w && y < h) image[static_cast<size_t>(y) * w + x] = 1;
  };
}
// One bit per pixel as the cover display takes a frame: rows top first of
// rowBytes, the leftmost pixel in the MSB, 1 = white, so ink clears a bit.
inline auto plotPacked(std::vector<uint8_t>& frame, const int w, const int h, const int rowBytes) {
  return [&frame, w, h, rowBytes](const int x, const int y) {
    if (x >= 0 && y >= 0 && x < w && y < h)
      frame[static_cast<size_t>(y) * rowBytes + x / 8] &= static_cast<uint8_t>(~(0x80 >> (x % 8)));
  };
}

template <class Plot>
void drawGlyph(Face& face, Plot&& plot, const uint32_t cp, const int cursorX, const int baseline) {
  EpdGlyph scratch;
  uint32_t index = 0;
  const EpdGlyph* glyph = face.font.getGlyph(cp, scratch, &index);
  if (!glyph || glyph->width == 0) return;
  if (!face.data->groups) {
    // An uncompressed face (the UI fonts): rows bit-contiguous, as GlyphBitmap.h reads them.
    const uint8_t* bits = &face.data->bitmap[glyph->dataOffset];
    for (int i = 0; i < glyph->width * glyph->height; ++i) {
      const int value =
          face.data->is2Bit ? (bits[i >> 2] >> (6 - (i & 3) * 2)) & 3 : (bits[i >> 3] >> (7 - (i & 7))) & 1;
      if (value != 0) plot(cursorX + glyph->left + i % glyph->width, baseline - glyph->top + i / glyph->width);
    }
    return;
  }
  const uint8_t* rows = glyphRows(face, index);
  if (!rows) return;
  const int stride = (glyph->width + 3) / 4;
  for (int gy = 0; gy < glyph->height; ++gy) {
    for (int gx = 0; gx < glyph->width; ++gx) {
      const int value = (rows[gy * stride + gx / 4] >> (6 - (gx % 4) * 2)) & 3;
      if (value != 0) plot(cursorX + glyph->left + gx, baseline - glyph->top + gy);  // BW: any grey
    }
  }
}

namespace detail {
// GfxRenderer::drawText's loop: ligatures, kerning with differential rounding,
// combining marks over their base. y is the line box's top. With Draw false it
// only measures. Returns the pen's travel.
template <bool Draw, class Plot>
int setText(Face& face, Plot&& plot, const int x, const int y, const std::string& text) {
  const int baseline = y + face.data->ascender;
  int lastBaseX = x, lastBaseLeft = 0, lastBaseWidth = 0, lastBaseTop = 0;
  int32_t prevAdvanceFP = 0;
  uint32_t prevCp = 0;
  const char* cursor = text.c_str();
  uint32_t cp;
  while ((cp = utf8NextCodepoint(reinterpret_cast<const uint8_t**>(&cursor)))) {
    if (utf8IsCombiningMark(cp)) {
      EpdGlyph markScratch;
      const EpdGlyph* mark = face.font.getGlyph(cp, markScratch);
      if (!mark || !Draw) continue;
      const auto anchor = combiningMark::anchorFor(cp);
      const int raise = combiningMark::raiseAboveBase(anchor, mark->top, mark->height, lastBaseTop);
      drawGlyph(face, plot, cp,
                combiningMark::anchorOver(anchor, lastBaseX, lastBaseLeft, lastBaseWidth, mark->left, mark->width),
                baseline - raise);
      continue;
    }
    cp = face.font.applyLigatures(cp, cursor);
    if (prevCp != 0) lastBaseX += fp4::toPixel(prevAdvanceFP + face.font.getKerning(prevCp, cp));
    EpdGlyph scratch;
    const EpdGlyph* glyph = face.font.getGlyph(cp, scratch);
    lastBaseLeft = glyph ? glyph->left : 0;
    lastBaseWidth = glyph ? glyph->width : 0;
    lastBaseTop = glyph ? glyph->top : 0;
    prevAdvanceFP = glyph ? glyph->advanceX : 0;
    if (Draw) drawGlyph(face, plot, cp, lastBaseX, baseline);
    prevCp = cp;
  }
  return lastBaseX + (prevCp != 0 ? fp4::toPixel(prevAdvanceFP) : 0) - x;
}
}  // namespace detail

// Sets `text` with its line box's top at y; returns the pen's travel.
template <class Plot>
int drawText(Face& face, Plot&& plot, const int x, const int y, const std::string& text) {
  return detail::setText<true>(face, plot, x, y, text);
}

// The pen's travel for `text`, as drawText sets it, drawing nothing.
inline int textAdvance(Face& face, const std::string& text) {
  return detail::setText<false>(face, [](int, int) {}, 0, 0, text);
}

// 8-bit grey from a one-byte-per-pixel ink image.
inline std::vector<uint8_t> toGrey(const Image& image, const uint8_t inkLevel = 0, const uint8_t paperLevel = 255) {
  std::vector<uint8_t> out(image.size());
  for (size_t i = 0; i < image.size(); ++i) out[i] = image[i] ? inkLevel : paperLevel;
  return out;
}

// Each pixel of an 8-bit grey image repeated factor x factor times.
inline std::vector<uint8_t> upscale(const std::vector<uint8_t>& grey, const int w, const int h, const int factor) {
  std::vector<uint8_t> out(static_cast<size_t>(w) * factor * h * factor);
  for (int y = 0; y < h * factor; ++y) {
    for (int x = 0; x < w * factor; ++x) {
      out[static_cast<size_t>(y) * w * factor + x] = grey[static_cast<size_t>(y / factor) * w + x / factor];
    }
  }
  return out;
}

inline void pngChunk(FILE* f, const char* type, const std::vector<uint8_t>& data) {
  const auto be = [f](const uint32_t v) {
    const uint8_t b[4] = {static_cast<uint8_t>(v >> 24), static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8),
                          static_cast<uint8_t>(v)};
    fwrite(b, 1, 4, f);
  };
  be(static_cast<uint32_t>(data.size()));
  fwrite(type, 1, 4, f);
  if (!data.empty()) fwrite(data.data(), 1, data.size(), f);
  uLong crc = crc32(0, reinterpret_cast<const Bytef*>(type), 4);
  if (!data.empty()) crc = crc32(crc, data.data(), static_cast<uInt>(data.size()));
  be(static_cast<uint32_t>(crc));
}

// 8-bit grey PNG of w x h pixels, rows top first.
inline bool writePng(const std::string& path, const std::vector<uint8_t>& grey, const int w, const int h) {
  std::vector<uint8_t> raw;
  raw.reserve(static_cast<size_t>(h) * (w + 1));
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);
    raw.insert(raw.end(), grey.begin() + static_cast<long>(y) * w, grey.begin() + static_cast<long>(y + 1) * w);
  }
  uLongf size = compressBound(static_cast<uLong>(raw.size()));
  std::vector<uint8_t> packed(size);
  if (compress(packed.data(), &size, raw.data(), static_cast<uLong>(raw.size())) != Z_OK) return false;
  packed.resize(size);
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  static const uint8_t SIGNATURE[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  fwrite(SIGNATURE, 1, sizeof(SIGNATURE), f);
  const std::vector<uint8_t> header = {static_cast<uint8_t>(w >> 24),
                                       static_cast<uint8_t>(w >> 16),
                                       static_cast<uint8_t>(w >> 8),
                                       static_cast<uint8_t>(w),
                                       static_cast<uint8_t>(h >> 24),
                                       static_cast<uint8_t>(h >> 16),
                                       static_cast<uint8_t>(h >> 8),
                                       static_cast<uint8_t>(h),
                                       8,
                                       0,
                                       0,
                                       0,
                                       0};
  pngChunk(f, "IHDR", header);
  pngChunk(f, "IDAT", packed);
  pngChunk(f, "IEND", {});
  return fclose(f) == 0;
}

}  // namespace preview
