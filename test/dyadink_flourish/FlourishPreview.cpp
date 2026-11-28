// dip-q1f.32: writes the closing flourishes as the cover display would show
// them, for the owner to judge: for each flourish and sample frame, a contact
// sheet PNG of the display every FRAME_MS of the time model, as each row lands
// (so a pass shows its scan line part way down), and an animated GIF at that
// pace. The display starts on the sample frame with the clock band and the
// pet, as it is before a lid close on a cover layout. Not a test: the host
// test project's DyadinkFlourishPreview target, which needs zlib (for the
// PNGs). `mise run flourish-preview` builds and runs it; by hand:
//   DyadinkFlourishPreview <output directory>
// The sample frames are a typographic jacket (JacketPattern.h, JacketType.h),
// a text page set in the same faces, and a dithered picture standing in for a
// book's cover.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "../dyadink_jacket/JacketFaces.h"
#include "PreviewDraw.h"
#include "clock_band.h"
#include "dyadink/CoverFlourish.h"
#include "dyadink/JacketPattern.h"
#include "dyadink/JacketType.h"
#include "dyadink/PetSprites.h"

namespace {
using namespace cover_flourish;
using Frame = std::vector<uint8_t>;  // HEIGHT rows of ROW_BYTES, 1 = white

constexpr int FRAME_MS = 40;
constexpr int SHEET_COLUMNS = 6;
constexpr int GUTTER = 12;

// ---- Text, set as JacketPreview.cpp sets it (PreviewDraw.h). ----
preview::Face titleFace(jacket_host::TITLE_DATA[0]);
preview::Face authorFace(jacket_host::AUTHOR_DATA[0]);
preview::Face bodyFace(jacket_host::AUTHOR_DATA[1]);
preview::Face jacketTitleFaces[] = {preview::Face(jacket_host::TITLE_DATA[0]),
                                    preview::Face(jacket_host::TITLE_DATA[1]),
                                    preview::Face(jacket_host::TITLE_DATA[2])};
preview::Face jacketAuthorFaces[] = {preview::Face(jacket_host::AUTHOR_DATA[0]),
                                     preview::Face(jacket_host::AUTHOR_DATA[1])};

void ink(Frame& f, const int x, const int y) { preview::plotPacked(f, WIDTH, HEIGHT, ROW_BYTES)(x, y); }

void drawText(preview::Face& face, Frame& f, const int x, const int y, const std::string& text) {
  preview::drawText(face, preview::plotPacked(f, WIDTH, HEIGHT, ROW_BYTES), x, y, text);
}

// ---- The sample frames. ----
Frame white() { return Frame(static_cast<size_t>(HEIGHT) * ROW_BYTES, 0xFF); }

Frame jacketFrame() {
  const jacket::Plan plan =
      jacket::plan("Middlemarch", "George Eliot", "/Books/middlemarch.epub", jacket_host::Faces{});
  Frame f = white();
  for (size_t i = 0; i < plan.titleLines.size(); ++i) {
    drawText(jacketTitleFaces[plan.titleSize], f, jacket::MARGIN,
             plan.layout.titleTop + static_cast<int>(i) * plan.titleLeading, plan.titleLines[i]);
  }
  if (!plan.author.empty()) {
    drawText(jacketAuthorFaces[plan.authorSize], f, jacket::MARGIN, plan.layout.authorTop, plan.author);
  }
  uint8_t row[ROW_BYTES];
  for (int y = 0; y < HEIGHT; ++y) {
    if (jacket::artRow(plan.pattern, plan.layout.fieldRows, y, row)) memcpy(&f[y * ROW_BYTES], row, ROW_BYTES);
  }
  return f;
}

// A text page in the cover's text layouts' manner: title, author, a passage.
Frame textFrame() {
  Frame f = white();
  drawText(titleFace, f, 18, 28, "Middlemarch");
  drawText(authorFace, f, 18, 62, "George Eliot");
  const char* passage =
      "For the growing good of the world is partly dependent on unhistoric acts; and that things are not so ill "
      "with you and me as they might have been, is half owing to the number who lived faithfully a hidden life, "
      "and rest in unvisited tombs.";
  std::string line, word;
  int y = 112;
  const auto flush = [&] {
    drawText(bodyFace, f, 18, y, line);
    y += bodyFace.data->advanceY + 4;
    line.clear();
  };
  for (const char* c = passage;; ++c) {
    if (*c == ' ' || *c == '\0') {
      const std::string next = line.empty() ? word : line + " " + word;
      if (jacket_host::width(bodyFace.font, next) > WIDTH - 36) {
        flush();
        line = word;
      } else {
        line = next;
      }
      word.clear();
      if (*c == '\0') break;
    } else {
      word += *c;
    }
  }
  if (!line.empty()) flush();
  for (int x = 18; x < WIDTH - 18; ++x) {  // a progress bar, 62 % along
    for (int t = 0; t < 6; ++t) {
      if (x < 18 + (WIDTH - 36) * 62 / 100 || t == 0 || t == 5) ink(f, x, 360 + t);
    }
  }
  return f;
}

// A dithered picture (Floyd-Steinberg), as a cover's frame is: a sun over hills.
Frame pictureFrame() {
  std::vector<float> grey(static_cast<size_t>(WIDTH) * HEIGHT);
  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {
      const float dx = static_cast<float>(x - 210), dy = static_cast<float>(y - 150);
      float v = 0.25f + 0.6f * static_cast<float>(y) / HEIGHT;
      if (dx * dx + dy * dy < 60.0f * 60.0f) v = 0.95f;
      const float hill = 300.0f + 40.0f * std::sin(static_cast<float>(x) / 40.0f);
      if (y > hill) v = 0.15f + 0.1f * std::sin(static_cast<float>(x + y) / 9.0f);
      grey[y * WIDTH + x] = v;
    }
  }
  Frame f = white();
  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {
      const float old = grey[y * WIDTH + x];
      const float now = old < 0.5f ? 0.0f : 1.0f;
      if (now == 0.0f) ink(f, x, y);
      const float e = old - now;
      if (x + 1 < WIDTH) grey[y * WIDTH + x + 1] += e * 7 / 16;
      if (y + 1 < HEIGHT) {
        if (x > 0) grey[(y + 1) * WIDTH + x - 1] += e * 3 / 16;
        grey[(y + 1) * WIDTH + x] += e * 5 / 16;
        if (x + 1 < WIDTH) grey[(y + 1) * WIDTH + x + 1] += e * 1 / 16;
      }
    }
  }
  return f;
}

// ---- The display after the flourish: the band and the pet, as drawNow. ----
const uint8_t* const PET_POSES = pet_sprites::SPRITES[PET_HOWARD - 1][0];
const pet_pose PET_AT{PET_FRAME_STAND, 0, 196};

void bandRow(const int row, uint8_t* out) {
  int8_t cells[5];
  clock_band_glyphs(10 * 60 + 24, 0, cells);
  if (row - CLOCK_BAND_FIRST_ROW < CLOCK_BAND_ROWS) {
    clock_band_line(cells, nullptr, nullptr, row - CLOCK_BAND_FIRST_ROW, out);
  } else {
    memset(out, 0xFF, ROW_BYTES);
  }
}

// The display, timed by the flourish's model: rows land one at a time.
class TimedDisplay final : public Io {
 public:
  TimedDisplay(const Frame& frame, Frame shown) : frame(frame), shown(std::move(shown)) {
    snapshots.push_back(this->shown);
  }

  bool frameRow(const int row, uint8_t* out) override {
    memcpy(out, &frame[row * ROW_BYTES], ROW_BYTES);
    return true;
  }
  bool writeRows(const int first, const int count, const uint8_t* rows) override {
    for (int i = 0; i < count; ++i) {
      memcpy(&shown[(first + i) * ROW_BYTES], rows + i * ROW_BYTES, ROW_BYTES);
      advance(ROW_US);
    }
    ++bursts;
    rowCount += count;
    return true;
  }
  void wait(const int ms) override { advance(ms * 1000); }

  void finish() { snapshots.push_back(shown); }

  const Frame& frame;
  Frame shown;
  std::vector<Frame> snapshots;
  long us = 0;
  int bursts = 0;
  int rowCount = 0;

 private:
  void advance(const long by) {
    const long before = us / (FRAME_MS * 1000);
    us += by;
    for (long f = before; f < us / (FRAME_MS * 1000); ++f) snapshots.push_back(shown);
  }
};

// The display before the lid closes: the frame, the band and the pet.
Frame shownBefore(const Frame& frame) {
  Frame f = frame;
  for (int r = CLOCK_BAND_FIRST_ROW; r < HEIGHT; ++r) bandRow(r, &f[r * ROW_BYTES]);
  for (int r = 0; r < PET_HEIGHT; ++r) {
    const int y = CLOCK_BAND_FIRST_ROW - PET_HEIGHT + r;
    pet_strip_line(PET_POSES, &PET_AT, r, &frame[y * ROW_BYTES], &f[y * ROW_BYTES]);
  }
  return f;
}

// Whether the pet is whole on `f`: drawing it again over its strip changes nothing.
bool petShown(const Frame& f) {
  const int top = CLOCK_BAND_FIRST_ROW - PET_HEIGHT;
  for (int r = 0; r < PET_HEIGHT; ++r) {
    uint8_t again[ROW_BYTES];
    pet_strip_line(PET_POSES, &PET_AT, r, &f[(top + r) * ROW_BYTES], again);
    if (memcmp(again, &f[(top + r) * ROW_BYTES], ROW_BYTES) != 0) return false;
  }
  return true;
}

// showFrame's tail: the band, then the pet over its kept rows.
void tail(TimedDisplay& d) {
  uint8_t rows[8 * ROW_BYTES];
  for (int r = CLOCK_BAND_FIRST_ROW; r < HEIGHT; r += 8) {
    const int n = std::min(8, HEIGHT - r);
    for (int i = 0; i < n; ++i) bandRow(r + i, rows + i * ROW_BYTES);
    d.writeRows(r, n, rows);
  }
  for (int r = 0; r < PET_HEIGHT; r += 8) {
    const int n = std::min(8, PET_HEIGHT - r);
    const int y = CLOCK_BAND_FIRST_ROW - PET_HEIGHT + r;
    for (int i = 0; i < n; ++i) {
      pet_strip_line(PET_POSES, &PET_AT, r + i, &d.frame[(y + i) * ROW_BYTES], rows + i * ROW_BYTES);
    }
    d.writeRows(y, n, rows);
  }
}

// ---- Output: GIFs and contact sheets (the PNG writer is PreviewDraw.h's). ----
// GIF's LZW, as gif.h (Charlie Tulip, public domain) codes it.
std::vector<uint8_t> lzw(const std::vector<uint8_t>& pixels, const int minCodeSize) {
  std::vector<uint8_t> out;
  uint32_t acc = 0;
  int bits = 0;
  int codeSize = minCodeSize + 1;
  const auto put = [&](const int code) {
    acc |= static_cast<uint32_t>(code) << bits;
    bits += codeSize;
    while (bits >= 8) {
      out.push_back(static_cast<uint8_t>(acc));
      acc >>= 8;
      bits -= 8;
    }
  };
  const int clear = 1 << minCodeSize;
  std::unordered_map<uint32_t, int> dict;
  int maxCode = clear + 1;
  put(clear);
  int cur = pixels[0];
  for (size_t i = 1; i < pixels.size(); ++i) {
    const uint32_t key = static_cast<uint32_t>(cur) << 8 | pixels[i];
    const auto found = dict.find(key);
    if (found != dict.end()) {
      cur = found->second;
      continue;
    }
    put(cur);
    dict[key] = ++maxCode;
    if (maxCode >= (1 << codeSize)) ++codeSize;
    if (maxCode == 4095) {
      put(clear);
      dict.clear();
      codeSize = minCodeSize + 1;
      maxCode = clear + 1;
    }
    cur = pixels[i];
  }
  put(cur);
  put(clear + 1);
  if (bits > 0) out.push_back(static_cast<uint8_t>(acc));
  return out;
}

// Frames at `delayCs` hundredths each, the first and last held longer.
bool writeGif(const std::string& path, const std::vector<Frame>& frames, const int delayCs) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  const auto u16 = [f](const int v) {
    fputc(v & 0xFF, f);
    fputc((v >> 8) & 0xFF, f);
  };
  fwrite("GIF89a", 1, 6, f);
  u16(WIDTH);
  u16(HEIGHT);
  fputc(0x80, f);  // a global table of two colours
  fputc(0, f);
  fputc(0, f);
  const uint8_t palette[] = {0, 0, 0, 255, 255, 255};
  fwrite(palette, 1, sizeof(palette), f);
  const uint8_t loop[] = {0x21, 0xFF, 0x0B, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 3, 1, 0, 0, 0};
  fwrite(loop, 1, sizeof(loop), f);
  for (size_t i = 0; i < frames.size(); ++i) {
    const int delay = i == 0 ? 80 : i + 1 == frames.size() ? 150 : delayCs;
    const uint8_t control[] = {0x21, 0xF9, 4, 0, static_cast<uint8_t>(delay), static_cast<uint8_t>(delay >> 8), 0, 0};
    fwrite(control, 1, sizeof(control), f);
    fputc(0x2C, f);
    u16(0);
    u16(0);
    u16(WIDTH);
    u16(HEIGHT);
    fputc(0, f);
    std::vector<uint8_t> pixels(static_cast<size_t>(WIDTH) * HEIGHT);
    for (int y = 0; y < HEIGHT; ++y) {
      for (int x = 0; x < WIDTH; ++x) pixels[y * WIDTH + x] = (frames[i][y * ROW_BYTES + x / 8] >> (7 - x % 8)) & 1;
    }
    fputc(2, f);
    const std::vector<uint8_t> data = lzw(pixels, 2);
    for (size_t at = 0; at < data.size(); at += 255) {
      const size_t n = std::min<size_t>(255, data.size() - at);
      fputc(static_cast<int>(n), f);
      fwrite(data.data() + at, 1, n, f);
    }
    fputc(0, f);
  }
  fputc(0x3B, f);
  return fclose(f) == 0;
}

// The display as it is on the cover: dark-ish grey for ink (DSP-05's low
// reflectivity is not shown), white for white.
bool writeSheet(const std::string& path, const std::vector<Frame>& frames) {
  const int count = static_cast<int>(frames.size());
  const int rows = (count + SHEET_COLUMNS - 1) / SHEET_COLUMNS;
  const int w = SHEET_COLUMNS * WIDTH + (SHEET_COLUMNS + 1) * GUTTER;
  const int h = rows * HEIGHT + (rows + 1) * GUTTER;
  std::vector<uint8_t> sheet(static_cast<size_t>(w) * h, 160);
  for (int i = 0; i < count; ++i) {
    const int left = GUTTER + (i % SHEET_COLUMNS) * (WIDTH + GUTTER);
    const int top = GUTTER + (i / SHEET_COLUMNS) * (HEIGHT + GUTTER);
    for (int y = 0; y < HEIGHT; ++y) {
      for (int x = 0; x < WIDTH; ++x) {
        sheet[(top + y) * w + left + x] = ((frames[i][y * ROW_BYTES + x / 8] >> (7 - x % 8)) & 1) ? 255 : 0;
      }
    }
  }
  return preview::writePng(path, sheet, w, h);
}
}  // namespace

int main(const int argc, char** argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s <output directory>\n", argv[0]);
    return 2;
  }
  const std::string dir = argv[1];
  struct Sample {
    const char* name;
    Frame frame;
  };
  const Sample samples[] = {{"jacket", jacketFrame()}, {"text", textFrame()}, {"picture", pictureFrame()}};
  struct Flourish {
    Kind kind;
    const char* name;
  };
  const Flourish flourishes[] = {{RIBBON, "ribbon"}, {CURTAIN, "curtain"}, {IRIS, "iris"}, {INK, "ink"}, {PET, "pet"}};
  uint8_t buffer[BURST_ROWS * ROW_BYTES];
  for (const Flourish& fl : flourishes) {
    for (const Sample& sample : samples) {
      TimedDisplay display(sample.frame, shownBefore(sample.frame));
      Pet pet;
      pet.frames = PET_POSES;
      pet.pose = PET_AT;
      pet.floor = CLOCK_BAND_FIRST_ROW;
      bool ok = play({fl.kind, CLOCK_BAND_FIRST_ROW, 62, pet}, display, buffer);
      if (fl.kind == PET) ok = ok && hop(pet, display, buffer);
      const long flourishUs = display.us;
      const int flourishRows = display.rowCount;
      tail(display);
      display.finish();
      if (!ok || display.shown != shownBefore(sample.frame)) {
        fprintf(stderr, "%s on %s does not end on the frame\n", fl.name, sample.name);
        return 1;
      }
      // The pet stays drawn through every frame but Pet's, which hops it in.
      size_t petMissing = 0;
      for (const Frame& f : display.snapshots) {
        if (!petShown(f)) ++petMissing;
      }
      if (fl.kind != PET && petMissing > 0) {
        fprintf(stderr, "%s on %s: the pet is missing from %zu frames\n", fl.name, sample.name, petMissing);
        return 1;
      }
      const std::string base = dir + "/" + fl.name + "-" + sample.name;
      if (!writeSheet(base + ".png", display.snapshots) || !writeGif(base + ".gif", display.snapshots, FRAME_MS / 10)) {
        fprintf(stderr, "cannot write %s\n", base.c_str());
        return 1;
      }
      printf(
          "%s.png/.gif: %d rows, %ld ms by the model (the band and pet after: %ld ms more), %zu frames, pet in %zu\n",
          base.c_str(), flourishRows, flourishUs / 1000, (display.us - flourishUs) / 1000, display.snapshots.size(),
          display.snapshots.size() - petMissing);
    }
  }
  return 0;
}
