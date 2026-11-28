// dip-q1f.30: writes the Word cover layout as PNGs for the owner to judge:
// CoverInfo.cpp's drawWord set again with the shared preview helpers
// (PreviewDraw.h, PreviewPages.h) in the same faces and spacing, from sample
// records read by the firmware's own cover_word code, with the clock band.
// Not a test: the host test project's DyadinkWordPreview target, which needs
// zlib (for the PNGs).
// `mise run word-preview` builds and runs it; by hand:
//   DyadinkWordPreview <output directory>
// Writes word-definition.png, word-book.png (a record with no definition)
// and sheet.png with both.
#include <builtinFonts/notosans_14_italic.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "PreviewPages.h"
#include "clock_band.h"
#include "dyadink/CoverWord.h"

namespace {
namespace page = preview::page;
using page::Frame;
constexpr int W = page::WIDTH;
constexpr int H = page::HEIGHT;
constexpr int MARGIN = 24;
constexpr int TEXT_WIDTH = W - 2 * MARGIN;

preview::Face italic(&notosans_14_italic);

// Greedy wrap as GfxRenderer::wrappedText does, at most maxLines.
std::vector<std::string> wrap(preview::Face& face, const std::string& text, const int maxLines) {
  std::vector<std::string> lines;
  std::string line;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find(' ', start);
    if (end == std::string::npos) end = text.size();
    const std::string word = text.substr(start, end - start);
    const std::string tried = line.empty() ? word : line + " " + word;
    if (!line.empty() && preview::textAdvance(face, tried) > TEXT_WIDTH) {
      lines.push_back(line);
      line = word;
    } else {
      line = tried;
    }
    start = end + 1;
  }
  if (!line.empty()) lines.push_back(line);
  if (static_cast<int>(lines.size()) > maxLines) lines.resize(maxLines);
  return lines;
}

// CoverInfo.cpp's drawWord.
Frame wordPage(const std::string& word, const std::string& line, const bool definition) {
  Frame f = page::whitePage();
  constexpr int RULE_GAP = 14, RULE_WIDTH = 48, RULE_HEIGHT = 2;
  const int top = 40;
  const int bottom = CLOCK_BAND_FIRST_ROW - 24;
  preview::Face& wordFace = preview::titleFaces[0];
  preview::Face& lineFace = definition ? preview::authorFaces[0] : italic;
  const int wordHeight = page::lineHeight(wordFace);
  const int lineHeight = page::lineHeight(lineFace);
  const auto wordLines = wrap(wordFace, word, 3);
  const int wordBlock = static_cast<int>(wordLines.size()) * wordHeight;
  const int fits = std::max(1, (bottom - top - wordBlock - 2 * RULE_GAP - RULE_HEIGHT) / lineHeight);
  const auto lines = line.empty() ? std::vector<std::string>{} : wrap(lineFace, line, std::min(fits, 5));
  const int under = lines.empty() ? 0 : 2 * RULE_GAP + RULE_HEIGHT + static_cast<int>(lines.size()) * lineHeight;
  int y = top + std::max(0, (bottom - top - wordBlock - under) / 2);
  for (const auto& text : wordLines) {
    page::drawText(wordFace, f, (W - preview::textAdvance(wordFace, text)) / 2, y, text);
    y += wordHeight;
  }
  if (!lines.empty()) {
    y += RULE_GAP;
    for (int r = y; r < y + RULE_HEIGHT; ++r) {
      for (int x = (W - RULE_WIDTH) / 2; x < (W + RULE_WIDTH) / 2; ++x) {
        f[r * page::ROW_BYTES + x / 8] &= static_cast<uint8_t>(~(0x80 >> (x % 8)));
      }
    }
    y += RULE_HEIGHT + RULE_GAP;
    for (const auto& text : lines) {
      page::drawText(lineFace, f, (W - preview::textAdvance(lineFace, text)) / 2, y, text);
      y += lineHeight;
    }
  }
  page::bandOver(f);
  return f;
}

// A history of one record as VocabularyStore writes it, read back by
// cover_word::recent, as CoverInfo.cpp's buildWordFrame reads the card.
Frame fromRecord(const std::string& json) {
  const auto readAt = [&json](const uint64_t at, char* out, const size_t n) {
    memcpy(out, json.data() + at, n);
    return true;
  };
  const auto words = cover_word::recent(json.size(), readAt);
  if (words.empty()) return page::whitePage();
  const cover_word::Entry& entry = words.front();
  const bool definition = !entry.definition.empty();
  return wordPage(entry.word, definition ? entry.definition : entry.title, definition);
}
}  // namespace

int main(const int argc, char** argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s <output directory>\n", argv[0]);
    return 2;
  }
  const std::string dir = argv[1];
  const Frame samples[] = {
      fromRecord("{\"v\":1,\"word\":\"susurrus\",\"headword\":\"susurrus\",\"definition\":\"susurrus "
                 "/su-SUR-us/\\nnoun\\nwhispering, murmuring, or rustling: the susurrus of the "
                 "leaves\",\"title\":\"The Night Circus\"}"),
      fromRecord("{\"v\":1,\"word\":\"tarns\",\"headword\":\"\",\"definition\":\"\\nnoun\\n\",\"title\":"
                 "\"Wuthering Heights\"}"),
  };
  const char* names[] = {"word-definition", "word-book"};
  constexpr int GUTTER = 16;
  const int sheetW = 2 * W + 3 * GUTTER, sheetH = H + 2 * GUTTER;
  std::vector<uint8_t> sheet(static_cast<size_t>(sheetW) * sheetH, 160);
  for (int s = 0; s < 2; ++s) {
    std::vector<uint8_t> grey(static_cast<size_t>(W) * H);
    for (int y = 0; y < H; ++y) {
      for (int x = 0; x < W; ++x) grey[y * W + x] = page::white(samples[s], x, y) ? 255 : 0;
    }
    const std::string name = dir + "/" + names[s] + ".png";
    if (!preview::writePng(name, grey, W, H)) {
      fprintf(stderr, "cannot write %s\n", name.c_str());
      return 1;
    }
    printf("%s\n", name.c_str());
    for (int y = 0; y < H; ++y) memcpy(&sheet[(GUTTER + y) * sheetW + GUTTER + s * (W + GUTTER)], &grey[y * W], W);
  }
  const std::string sheetPath = dir + "/sheet.png";
  if (!preview::writePng(sheetPath, sheet, sheetW, sheetH)) return 1;
  printf("%s\n", sheetPath.c_str());
  return 0;
}
