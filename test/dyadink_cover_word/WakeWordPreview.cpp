// dip-q1f.30: writes panel B's card for the word the lid opened on as PNGs
// for the owner to judge: EpubReaderDyadink.cpp's drawWakeWord set again with
// the shared preview helpers (PreviewDraw.h) in the same faces and spacing,
// from sample records read by the firmware's own cover_word::find.
// Not a test: the host test project's DyadinkWakeWordPreview target, which
// needs zlib (for the PNGs). By hand:
//   DyadinkWakeWordPreview <output directory>
// Writes wake-word-<n>.png for each sample and sheet.png with them all.
#include <builtinFonts/archivo_10_regular.h>
#include <builtinFonts/archivo_11_medium.h>
#include <builtinFonts/notosans_12_bold.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_14_italic.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_18_bold.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "PreviewDraw.h"
#include "dyadink/CoverWord.h"

namespace {
constexpr int W = 480;  // a GDEQ0426T82 panel in portrait
constexpr int H = 800;

preview::Face heading(&archivo_11_medium);  // UI_12 bold
preview::Face hint(&archivo_10_regular);    // UI_10
preview::Face wordFace(&notosans_18_bold);
preview::Face body(&notosans_14_regular);
preview::Face italic(&notosans_14_italic);
preview::Face small(&notosans_12_regular);
preview::Face smallBold(&notosans_12_bold);

int lineHeight(const preview::Face& face) { return face.data->advanceY; }

// Greedy wrap as GfxRenderer::wrappedText does, at most maxLines.
std::vector<std::string> wrap(preview::Face& face, const std::string& text, const int width, const int maxLines) {
  std::vector<std::string> lines;
  std::string line;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find(' ', start);
    if (end == std::string::npos) end = text.size();
    const std::string word = text.substr(start, end - start);
    const std::string tried = line.empty() ? word : line + " " + word;
    if (!line.empty() && preview::textAdvance(face, tried) > width) {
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

// EpubReaderDyadink.cpp's drawWakeWord.
preview::Image card(const cover_word::Entry& word) {
  preview::Image image = preview::blankImage(W, H);
  auto plot = preview::plotImage(image, W, H);
  const auto text = [&](preview::Face& face, const int x, const int y, const std::string& s) {
    preview::drawText(face, plot, x, y, s);
  };
  constexpr int SIDE = 36, RULE_WIDTH = 48, RULE_HEIGHT = 2, GAP = 18, SENTENCE_LINES = 6;
  const int textWidth = W - 2 * SIDE;
  const int hintHeight = lineHeight(hint);
  const int bottom = H - 40 - hintHeight - GAP;
  int y = 48;
  text(heading, SIDE, y, "A word you looked up");
  y += 48;
  for (const auto& line : wrap(wordFace, word.word, textWidth, 2)) {
    text(wordFace, SIDE, y, line);
    y += lineHeight(wordFace);
  }
  y += GAP;
  for (int r = y; r < y + RULE_HEIGHT; ++r) {
    for (int x = SIDE; x < SIDE + RULE_WIDTH; ++x) plot(x, r);
  }
  y += RULE_HEIGHT + GAP;
  const int lh = lineHeight(body), sh = lineHeight(small);
  const std::string quoted = word.sentence.empty() ? std::string() : "\xE2\x80\x9C" + word.sentence + "\xE2\x80\x9D";
  const auto sentence = quoted.empty() ? std::vector<std::string>{} : wrap(italic, quoted, textWidth, SENTENCE_LINES);
  const auto title = word.title.empty() ? std::vector<std::string>{} : wrap(small, word.title, textWidth, 2);
  const int metIn = sentence.empty() ? 0 : GAP + sh + static_cast<int>(sentence.size()) * lh;
  const int book = title.empty() ? 0 : GAP / 2 + static_cast<int>(title.size()) * sh;
  const int room = bottom - y - metIn - book;
  if (!word.definition.empty() && room >= lh) {
    for (const auto& line : wrap(body, word.definition, textWidth, room / lh)) {
      text(body, SIDE, y, line);
      y += lh;
    }
  }
  if (!sentence.empty()) {
    y += GAP;
    text(smallBold, SIDE, y, "Where you met it");
    y += sh;
    for (const auto& line : sentence) {
      text(italic, SIDE, y, line);
      y += lh;
    }
  }
  if (!title.empty()) {
    y += GAP / 2;
    for (const auto& line : title) {
      text(small, SIDE, y, line);
      y += sh;
    }
  }
  text(hint, SIDE, H - 40 - hintHeight, "Turn the page to read on.");
  return image;
}

// One record as VocabularyStore writes it, read back as CoverInfo.cpp's
// shownWord reads the card.
cover_word::Entry fromRecord(const std::string& json, const std::string& word) {
  const auto readAt = [&json](const uint64_t at, char* out, const size_t n) {
    memcpy(out, json.data() + at, n);
    return true;
  };
  cover_word::Entry entry;
  if (!cover_word::find(json.size(), readAt, cover_word::wordKey(word), entry))
    fprintf(stderr, "no %s\n", word.c_str());
  return entry;
}
}  // namespace

int main(const int argc, char** argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s <output directory>\n", argv[0]);
    return 2;
  }
  const std::string dir = argv[1];
  const cover_word::Entry samples[] = {
      fromRecord("{\"v\":1,\"word\":\"susurrus\",\"headword\":\"susurrus\",\"definition\":\"susurrus "
                 "/su-SUR-us/\\nnoun\\nwhispering, murmuring, or rustling: the susurrus of the "
                 "leaves\",\"title\":\"The Night Circus\",\"sentence\":\"The tent was filled with a soft "
                 "susurrus, as though the audience shared a secret none of them would say aloud.\"}",
                 "susurrus"),
      fromRecord("{\"v\":1,\"word\":\"tarn\",\"headword\":\"tarn\",\"definition\":\"tarn\\nnoun\\na small "
                 "mountain lake\",\"title\":\"Wuthering Heights\"}",
                 "tarn"),
      fromRecord("{\"v\":1,\"word\":\"perspicacious\",\"headword\":\"perspicacious\",\"definition\":\"1. having a "
                 "ready insight into and understanding of things\\n2. keen in mental perception and understanding; "
                 "discerning\\n3. archaic: having keen sight\\nfrom Latin perspicax, perspicac-, seeing clearly, "
                 "from perspicere, to look at closely\",\"title\":\"A Very Long Title of a Book: Being an Account "
                 "of Several Things That Happened Over a Long Time\",\"sentence\":\"She was, he had long since "
                 "decided, the most perspicacious person in the county, and it was for exactly that reason that "
                 "he had avoided her for the better part of three years, through two hard winters and a wet "
                 "summer, and the business with the mill.\"}",
                 "perspicacious"),
  };
  constexpr int COUNT = static_cast<int>(sizeof(samples) / sizeof(samples[0]));
  constexpr int GUTTER = 16;
  const int sheetW = COUNT * W + (COUNT + 1) * GUTTER, sheetH = H + 2 * GUTTER;
  std::vector<uint8_t> sheet(static_cast<size_t>(sheetW) * sheetH, 160);
  for (int s = 0; s < COUNT; ++s) {
    const auto grey = preview::toGrey(card(samples[s]));
    const std::string name = dir + "/wake-word-" + std::to_string(s + 1) + ".png";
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
