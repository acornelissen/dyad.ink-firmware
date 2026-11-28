// dip-q1f.39: builds the literary clock's pack from a source of passages, and
// contact sheets for the owner to judge. Not a test: the host test project's
// DyadinkLiteraryClockPack target, which needs zlib (for the PNGs).
// `mise run literary-clock` builds it and runs it on
// scripts/literary_clock/passages.txt; by hand:
//   DyadinkLiteraryClockPack <passages.txt> <output directory> [step minutes, 15 or more]
// It writes literary_clock.bin, to copy to the SD card's root, checked with
// the firmware's own reader (LiteraryClock.h); passages.png, each passage's
// page under the clock band at its time; and day.png, every slot of the day
// at half size.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "LiteraryClockDraw.h"
#include "clock_band.h"

namespace {
using literary_draw::HEIGHT;
using literary_draw::Image;
using literary_draw::WIDTH;

// The page as the closed reader shows it: the clock band over its bottom rows
// at `minuteOfDay` (its date rows left black).
Image withBand(Image image, const int minuteOfDay) {
  int8_t cells[5];
  clock_band_glyphs(static_cast<uint16_t>(minuteOfDay), 0, cells);
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  for (int y = CLOCK_BAND_FIRST_ROW; y < CLOCK_LCD_HEIGHT; ++y) {
    const int bandRow = y - CLOCK_BAND_FIRST_ROW;
    if (bandRow < CLOCK_BAND_ROWS) {
      clock_band_line(cells, nullptr, nullptr, bandRow, line);
    } else {
      std::memset(line, 0, sizeof(line));
    }
    for (int x = 0; x < WIDTH; ++x) image[y * WIDTH + x] = ((line[x / 8] >> (7 - x % 8)) & 1) ? 0 : 1;
  }
  return image;
}

// Pages laid out on a sheet, `scale` 1 or 2 (each 2x2 averaged).
struct Sheet {
  int columns, scale, cellW, cellH, w, h;
  std::vector<uint8_t> grey;
  Sheet(const int count, const int columns, const int scale)
      : columns(columns),
        scale(scale),
        cellW(WIDTH / scale),
        cellH(HEIGHT / scale),
        w(columns * cellW + (columns + 1) * GUTTER),
        h(((count + columns - 1) / columns) * cellH + (((count + columns - 1) / columns) + 1) * GUTTER),
        grey(static_cast<size_t>(w) * h, 160) {}
  static constexpr int GUTTER = 12;
  void put(const int i, const Image& image) {
    const int left = GUTTER + (i % columns) * (cellW + GUTTER);
    const int top = GUTTER + (i / columns) * (cellH + GUTTER);
    for (int y = 0; y < cellH; ++y) {
      for (int x = 0; x < cellW; ++x) {
        int ink = 0;
        for (int dy = 0; dy < scale; ++dy) {
          for (int dx = 0; dx < scale; ++dx) ink += image[(y * scale + dy) * WIDTH + x * scale + dx];
        }
        grey[(top + y) * w + left + x] = static_cast<uint8_t>(255 - 255 * ink / (scale * scale));
      }
    }
  }
};

std::string hhmm(const int minute) {
  char text[8];
  snprintf(text, sizeof(text), "%02d:%02d", minute / 60, minute % 60);
  return text;
}
}  // namespace

int main(const int argc, char** argv) {
  if (argc < 3 || argc > 4) {
    fprintf(stderr, "usage: %s <passages.txt> <output directory> [step minutes, 15 or more]\n", argv[0]);
    return 2;
  }
  const int step = argc == 4 ? atoi(argv[3]) : 15;
  if (step < literary_clock::MIN_STEP_MINUTES || step > 1440 || 1440 % step != 0) {
    fprintf(stderr, "the step must divide the day's 1440 minutes and be at least %d (the firmware refuses less)\n",
            literary_clock::MIN_STEP_MINUTES);
    return 2;
  }
  std::ifstream in(argv[1]);
  if (!in) {
    fprintf(stderr, "cannot read %s\n", argv[1]);
    return 1;
  }
  std::vector<literary_type::Record> records;
  std::string line;
  int number = 0;
  bool bad = false;
  while (std::getline(in, line)) {
    ++number;
    literary_type::Record r;
    std::string error;
    if (literary_type::parseLine(line, r, error)) {
      records.push_back(r);
    } else if (!error.empty()) {
      fprintf(stderr, "%s:%d: %s\n", argv[1], number, error.c_str());
      bad = true;
    }
  }
  if (bad) return 1;

  std::vector<literary_draw::Slot> slots;
  std::vector<std::string> notes;
  const std::vector<uint8_t> pack = literary_draw::pack(records, static_cast<uint16_t>(step), slots, notes);
  for (const auto& note : notes) fprintf(stderr, "note: %s\n", note.c_str());

  literary_clock::Header header;
  if (!literary_clock::read(pack.data(), pack.size(), pack.size(), cover_frame::FRAME_BYTES, header)) {
    fprintf(stderr, "the pack fails the firmware's own check\n");
    return 1;
  }
  const std::string dir = argv[2];
  const std::string packPath = dir + "/literary_clock.bin";
  FILE* f = fopen(packPath.c_str(), "wb");
  if (!f || fwrite(pack.data(), 1, pack.size(), f) != pack.size() || fclose(f) != 0) {
    fprintf(stderr, "cannot write %s\n", packPath.c_str());
    return 1;
  }

  int passages = 0;
  for (const auto& s : slots) passages += s.record >= 0 ? 1 : 0;
  Sheet passageSheet(std::max(passages, 1), 4, 1);
  Sheet day(static_cast<int>(slots.size()), 12, 2);
  int placed = 0;
  for (size_t s = 0; s < slots.size(); ++s) {
    const int minute = static_cast<int>(s) * step;
    Image image(static_cast<size_t>(WIDTH) * HEIGHT);
    const uint8_t* rows = pack.data() + literary_clock::frameOffset(header, static_cast<uint32_t>(s));
    for (int y = 0; y < HEIGHT; ++y) {
      for (int x = 0; x < WIDTH; ++x) {
        image[y * WIDTH + x] = ((rows[y * cover_frame::ROW_BYTES + x / 8] >> (7 - x % 8)) & 1) ? 0 : 1;
      }
    }
    const Image shown = withBand(image, minute);
    day.put(static_cast<int>(s), shown);
    if (slots[s].record < 0) continue;
    const auto& r = records[static_cast<size_t>(slots[s].record)];
    passageSheet.put(placed++, shown);
    printf("%s  %d px  %s, %s\n", hhmm(minute).c_str(), slots[s].size, r.title.c_str(), r.author.c_str());
  }
  if (!preview::writePng(dir + "/passages.png", passageSheet.grey, passageSheet.w, passageSheet.h) ||
      !preview::writePng(dir + "/day.png", day.grey, day.w, day.h)) {
    fprintf(stderr, "cannot write the sheets\n");
    return 1;
  }
  printf("%s: %d slots of %d minutes, %d with a passage, %d with the time in words, %zu bytes\n", packPath.c_str(),
         static_cast<int>(slots.size()), step, passages, static_cast<int>(slots.size()) - passages, pack.size());
  printf("%s/passages.png\n%s/day.png\n", dir.c_str(), dir.c_str());
  return 0;
}
