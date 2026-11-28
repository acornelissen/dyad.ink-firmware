#pragma once

// dip-q1f.39: the literary clock's pages drawn on the host, with the
// firmware's own compressed Noto Sans glyphs set as GfxRenderer::drawText
// sets them in BW mode (test/dyadink_preview/PreviewDraw.h), and packed as
// LiteraryClock.h's pack. Include it in one file per program: PreviewDraw.h
// defines tinflate's checksum hooks.
#include <PreviewDraw.h>
#include <Utf8.h>
#include <builtinFonts/notosans_12_bold.h>
#include <builtinFonts/notosans_12_italic.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_14_bold.h>
#include <builtinFonts/notosans_14_italic.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_16_bold.h>
#include <builtinFonts/notosans_16_italic.h>
#include <builtinFonts/notosans_16_regular.h>
#include <builtinFonts/notosans_18_bold.h>
#include <builtinFonts/notosans_18_italic.h>
#include <builtinFonts/notosans_18_regular.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "LiteraryClockType.h"
#include "dyadink/CoverFrame.h"
#include "dyadink/LiteraryClock.h"

namespace literary_draw {

using literary_type::Style;

using preview::Face;

inline Face& face(const Style style, const int size) {
  static Face faces[3][4] = {
      {Face(&notosans_18_regular), Face(&notosans_16_regular), Face(&notosans_14_regular), Face(&notosans_12_regular)},
      {Face(&notosans_18_bold), Face(&notosans_16_bold), Face(&notosans_14_bold), Face(&notosans_12_bold)},
      {Face(&notosans_18_italic), Face(&notosans_16_italic), Face(&notosans_14_italic), Face(&notosans_12_italic)},
  };
  const int s = size >= 18 ? 0 : size >= 16 ? 1 : size >= 14 ? 2 : 3;
  return faces[static_cast<int>(style)][s];
}

constexpr int WIDTH = cover_frame::WIDTH;
constexpr int HEIGHT = cover_frame::HEIGHT;
using preview::Image;  // WIDTH x HEIGHT, 1 = ink

// The first code point of `text` the face cannot draw (it would draw the
// replacement glyph), or 0.
inline uint32_t missing(const Style style, const int size, const std::string& text) {
  Face& f = face(style, size);
  const char* cursor = text.c_str();
  uint32_t cp;
  while ((cp = utf8NextCodepoint(reinterpret_cast<const uint8_t**>(&cursor)))) {
    if (cp != ' ' && !f.font.hasCodepoint(cp)) return cp;
  }
  return 0;
}

// literary_type's Measure, with the faces drawn with.
struct Measure {
  int advance(const Style style, const int size, const std::string& text) const {
    return preview::textAdvance(face(style, size), text);
  }
  int lineHeight(const int size) const { return face(Style::REGULAR, size).data->advanceY; }
};

enum class Align : uint8_t { LEFT, RIGHT, CENTRE };

inline int drawLines(Image& image, const std::vector<literary_type::Line>& lines, const int size, const Align align,
                     int y) {
  const Measure m;
  const auto plot = preview::plotImage(image, WIDTH, HEIGHT);
  const int lineHeight = m.lineHeight(size);
  for (const auto& line : lines) {
    const int width = literary_type::lineWidth(line, size, m);
    int x = literary_type::MARGIN;
    if (align == Align::RIGHT) x = literary_type::MARGIN + literary_type::TEXT_WIDTH - width;
    if (align == Align::CENTRE) x = (WIDTH - width) / 2;
    for (size_t i = 0; i < line.size(); ++i) {
      if (i > 0) x += m.advance(Style::REGULAR, size, " ");
      for (const auto& run : line[i]) x += preview::drawText(face(run.style, size), plot, x, y, run.text);
    }
    y += lineHeight;
  }
  return y;
}

// A passage's page; empty when it does not fit.
inline Image passagePage(const literary_type::Record& r) {
  const auto l = literary_type::layout(r, Measure{});
  if (!l.fits) return Image();
  Image image = preview::blankImage(WIDTH, HEIGHT);
  int y = drawLines(image, l.passage, l.size, Align::LEFT, l.top);
  y = drawLines(image, l.title, literary_type::ATTRIBUTION_SIZE, Align::RIGHT, y + literary_type::ATTRIBUTION_GAP);
  drawLines(image, l.author, literary_type::ATTRIBUTION_SIZE, Align::RIGHT, y);
  return image;
}

// The time in words, for a slot with no passage.
inline Image wordsPage(const int minuteOfDay) {
  const auto l = literary_type::wordsLayout(literary_type::timeInWords(minuteOfDay), Measure{});
  Image image = preview::blankImage(WIDTH, HEIGHT);
  int y = drawLines(image, l.time, literary_type::WORDS_SIZE, Align::CENTRE, l.top);
  if (!l.part.empty()) drawLines(image, l.part, literary_type::PART_SIZE, Align::CENTRE, y + literary_type::WORDS_GAP);
  return image;
}

// The page as the cover display takes it: rows top first, the leftmost pixel
// in the MSB, 1 = white.
inline void frame(const Image& image, uint8_t* out) {
  for (int y = 0; y < HEIGHT; ++y) {
    for (int xb = 0; xb < cover_frame::ROW_BYTES; ++xb) {
      uint8_t v = 0;
      for (int bit = 0; bit < 8; ++bit) {
        if (!image[y * WIDTH + xb * 8 + bit]) v |= static_cast<uint8_t>(0x80 >> bit);
      }
      out[y * cover_frame::ROW_BYTES + xb] = v;
    }
  }
}

// The first code point of the record that a face it is set in lacks, or 0.
inline uint32_t undrawable(const literary_type::Record& r) {
  using literary_type::words;
  for (const auto& w : words(r.passage, Style::REGULAR, true)) {
    for (const auto& run : w) {
      for (const int size : literary_type::PASSAGE_SIZES) {
        if (const uint32_t cp = missing(run.style, size, run.text)) return cp;
      }
    }
  }
  if (const uint32_t cp = missing(Style::ITALIC, literary_type::ATTRIBUTION_SIZE, r.title)) return cp;
  return missing(Style::REGULAR, literary_type::ATTRIBUTION_SIZE, "\xE2\x80\x94 " + r.author);
}

// What went into each slot, for the tool's report.
struct Slot {
  int record = -1;  // index in the records, or -1 for the time in words
  int size = 0;     // the passage's
};

// The pack for `records` at `step` minutes (dividing the day): each slot the
// passage for its first minute when one is given, else the time in words.
// `slots` says which. Records whose minute is not a slot's start, or whose
// slot is taken by an earlier record, or that do not fit, are left out and
// named in `notes`.
inline std::vector<uint8_t> pack(const std::vector<literary_type::Record>& records, const uint16_t step,
                                 std::vector<Slot>& slots, std::vector<std::string>& notes) {
  const uint32_t count = literary_clock::MINUTES_PER_DAY / step;
  slots.assign(count, Slot{});
  std::vector<Image> pages(count);
  for (size_t i = 0; i < records.size(); ++i) {
    const auto& r = records[i];
    const std::string where = "line for " + std::to_string(r.minute / 60) + ":" + (r.minute % 60 < 10 ? "0" : "") +
                              std::to_string(r.minute % 60) + " (" + r.title + ")";
    if (r.minute % step != 0) {
      notes.push_back(where + ": not on a " + std::to_string(step) + " minute slot's start, left out");
      continue;
    }
    const uint32_t s = static_cast<uint32_t>(r.minute) / step;
    if (slots[s].record >= 0) {
      notes.push_back(where + ": the slot has a passage already, left out");
      continue;
    }
    if (const uint32_t cp = undrawable(r)) {
      char hex[16];
      snprintf(hex, sizeof(hex), "U+%04X", static_cast<unsigned>(cp));
      notes.push_back(where + ": the faces cannot draw " + hex + ", left out");
      continue;
    }
    Image page = passagePage(r);
    if (page.empty()) {
      notes.push_back(where + ": does not fit the page even at the smallest size, left out");
      continue;
    }
    slots[s] = Slot{static_cast<int>(i), literary_type::layout(r, Measure{}).size};
    pages[s] = std::move(page);
  }
  std::vector<uint8_t> out(literary_clock::HEADER_BYTES + static_cast<size_t>(count) * cover_frame::FRAME_BYTES);
  literary_clock::write(step, cover_frame::FRAME_BYTES, out.data());
  for (uint32_t s = 0; s < count; ++s) {
    if (pages[s].empty()) pages[s] = wordsPage(static_cast<int>(s * step));
    frame(pages[s], out.data() + literary_clock::HEADER_BYTES + static_cast<size_t>(s) * cover_frame::FRAME_BYTES);
  }
  return out;
}

}  // namespace literary_draw
