// dip-q1f.40: writes the cover pet's seasonal scenery as PNGs for the owner
// to judge, drawn by the firmware's own overlay (CoverScenery.h) over sample
// frames as CoverDisplay.cpp streams them: a picture cover with the band and
// without, a typographic jacket (JacketPattern.h, JacketType.h) under the
// band, a Book info page with the pet on its progress bar (and one whose long
// title leaves no room), and a Last line read page with a long line. Each of
// the three pets is drawn over the rows kept for it (ulp/pet.c's
// pet_strip_line), in three poses along its floor. Not a test: the host test
// project's DyadinkSceneryPreview target, which needs zlib (for the PNGs).
// `mise run scenery-preview` builds and runs it; by hand:
//   DyadinkSceneryPreview <output directory>
// Each sample gets NAME-SEASON.png, a column for each pet and pose, and
// NAME-SEASON-zoom.png, the rows round the floor of each column at 3x.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "PreviewPages.h"
#include "clock_band.h"
#include "dyadink/CoverScenery.h"
#include "dyadink/PetSprites.h"
#include "dyadink/ReadingLog.h"
#include "pet.h"

namespace {
constexpr int W = cover_scenery::WIDTH;
constexpr int H = cover_scenery::HEIGHT;
constexpr int ROW_BYTES = cover_scenery::ROW_BYTES;
namespace page = preview::page;
using page::Frame;
using preview::authorFaces;
using preview::titleFaces;
static_assert(W == page::WIDTH && H == page::HEIGHT, "the scenery is a frame's size");

void fillRect(Frame& f, const int x0, const int y0, const int w, const int h) {
  const auto plot = preview::plotPacked(f, W, H, ROW_BYTES);
  for (int y = y0; y < y0 + h; ++y) {
    for (int x = x0; x < x0 + w; ++x) plot(x, y);
  }
}

// CoverInfo.cpp's Book info page (drawPage) with no forecast: the title and
// author, the bar the pet stands on, and the percentage under it. `floor`
// is the pet's: the bar's top, from its left end to where its fill reaches.
struct PetFloor {
  int row, left, right;
};
Frame bookInfoPage(const std::string& title, const std::string& author, const int percent, PetFloor& floor) {
  constexpr int MARGIN = 24, TEXT_WIDTH = W - 2 * MARGIN, BAR_HEIGHT = 14;
  Frame f = page::whitePage();
  const int y = page::drawParagraph(titleFaces[0], f, MARGIN, 48, TEXT_WIDTH, title, true, 5);
  page::drawParagraph(authorFaces[0], f, MARGIN, y + 16, TEXT_WIDTH, author, true, 2);
  const int percentHeight = page::lineHeight(authorFaces[0]);
  const int barY = CLOCK_BAND_FIRST_ROW - 32 - percentHeight - 10 - BAR_HEIGHT;
  fillRect(f, MARGIN, barY, TEXT_WIDTH, 2);
  fillRect(f, MARGIN, barY + BAR_HEIGHT - 2, TEXT_WIDTH, 2);
  fillRect(f, MARGIN, barY, 2, BAR_HEIGHT);
  fillRect(f, MARGIN + TEXT_WIDTH - 2, barY, 2, BAR_HEIGHT);
  const int fill = (TEXT_WIDTH - 8) * percent / 100;
  fillRect(f, MARGIN + 4, barY + 4, fill, BAR_HEIGHT - 8);
  const std::string label = std::to_string(percent) + "%";
  page::drawText(authorFaces[0], f, (W - jacket_host::width(authorFaces[0].font, label)) / 2, barY + BAR_HEIGHT + 10,
                 label);
  floor = PetFloor{barY, MARGIN, MARGIN + 4 + fill};
  return f;
}

// CoverInfo.cpp's Last line read page with a line long enough to fill it:
// the title, then the line down to TEXT_BOTTOM - 24.
Frame lastLinePage() {
  constexpr int MARGIN = 24;
  Frame f = page::whitePage();
  const int top = page::drawParagraph(titleFaces[2], f, MARGIN, 40, W - 2 * MARGIN, "Middlemarch", true) + 28;
  const int bottom = CLOCK_BAND_FIRST_ROW - 24;
  const std::string line =
      "But the effect of her being on those around her was incalculably diffusive: for the growing good of the "
      "world is partly dependent on unhistoric acts; and that things are not so ill with you and me as they might "
      "have been, is half owing to the number who lived faithfully a hidden life, and rest in unvisited tombs. "
      "Her finely touched spirit had still its fine issues, though they were not widely visible.";
  // As drawLastLine does: lines from the top, centred in the room, that fit.
  const int lh = page::lineHeight(titleFaces[0]);
  std::vector<std::string> lines;
  {
    std::string cur;
    size_t start = 0;
    while (start < line.size()) {
      size_t end = line.find(' ', start);
      if (end == std::string::npos) end = line.size();
      const std::string word = line.substr(start, end - start);
      const std::string tried = cur.empty() ? word : cur + " " + word;
      if (!cur.empty() && jacket_host::width(titleFaces[0].font, tried) > W - 2 * MARGIN) {
        lines.push_back(cur);
        cur = word;
      } else {
        cur = tried;
      }
      start = end + 1;
    }
    if (!cur.empty()) lines.push_back(cur);
  }
  const int fits = (bottom - top) / lh;
  if (static_cast<int>(lines.size()) > fits) lines.erase(lines.begin(), lines.end() - fits);
  int y = top + std::max(0, (bottom - top - static_cast<int>(lines.size()) * lh) / 2);
  for (const auto& l : lines) {
    page::drawText(titleFaces[0], f, MARGIN, y, l);  // the 18 px face's metrics
    y += lh;
  }
  return f;
}

struct Sample {
  const char* name;
  Frame frame;
  bool picture;  // cover_art::isPicture: no type of ours to keep clear of
  bool band;
  PetFloor floor;
};

// CoverDisplay.cpp's sceneryFor, on the host, with a pet chosen: a page set
// in type keeps the scenery clear of its lowest ink above the floor.
cover_scenery::Overlay sceneryFor(const Sample& s, const pet_season::Season season, const int32_t day) {
  cover_scenery::Facts facts;
  facts.petChosen = true;
  facts.picture = s.picture;
  const cover_scenery::Backdrop backdrop = cover_scenery::choose(facts);
  cover_scenery::Overlay o;
  if (backdrop == cover_scenery::Backdrop::NONE) return o;
  o.season = season;
  o.day = day;
  o.floor = s.floor.row;
  o.left = s.floor.left;
  o.right = s.floor.right;
  o.onPicture = backdrop == cover_scenery::Backdrop::PICTURE;
  const auto read = [&s](const int y, uint8_t* row) {
    memcpy(row, &s.frame[y * ROW_BYTES], ROW_BYTES);
    return true;
  };
  o.first = o.onPicture ? s.floor.row - cover_scenery::BAND_ROWS : cover_scenery::firstRow(s.floor.row, read);
  return o;
}

// The display as streamFrame leaves it: the frame with its overlay, the
// pet's rows kept with the same overlay, the band, then the pet over them.
Frame shown(const Sample& s, const cover_scenery::Overlay& o, const int character, const pet_pose& pose) {
  Frame f = s.frame;
  for (int y = 0; y < H; ++y) cover_scenery::applyRow(o, y, &f[y * ROW_BYTES]);
  const int top = s.floor.row - PET_HEIGHT;
  Frame kept = s.frame;
  for (int r = 0; r < PET_HEIGHT; ++r) cover_scenery::applyRow(o, top + r, &kept[(top + r) * ROW_BYTES]);
  if (s.band) page::bandOver(f);
  for (int r = 0; r < PET_HEIGHT; ++r) {
    pet_strip_line(&pet_sprites::SPRITES[character - 1][0][0], &pose, r, &kept[(top + r) * ROW_BYTES],
                   &f[(top + r) * ROW_BYTES]);
  }
  return f;
}

std::vector<uint8_t> grey(const Frame& f) {
  std::vector<uint8_t> g(static_cast<size_t>(W) * H);
  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) g[y * W + x] = page::white(f, x, y) ? 255 : 0;
  }
  return g;
}

struct Column {
  int character;
  uint8_t frame;
  uint8_t flip;
  float along;  // 0..1 along the floor
};
}  // namespace

int main(const int argc, char** argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s <output directory>\n", argv[0]);
    return 2;
  }
  const std::string dir = argv[1];
  PetFloor bookFloor{}, longFloor{};
  Frame book = bookInfoPage("The Remains of the Day", "Kazuo Ishiguro", 62, bookFloor);
  Frame longBook = bookInfoPage("The Strange Case of Dr Jekyll and Mr Hyde and Other Tales of Terror and Mystery",
                                "Robert Louis Stevenson", 35, longFloor);
  const PetFloor band{CLOCK_BAND_FIRST_ROW, 0, W};
  Sample samples[] = {
      {"picture", page::picturePage(0.25f), true, true, band},
      {"picture-noband", page::picturePage(0.25f), true, false, {H, 0, W}},
      {"jacket", page::jacketPage(), false, true, band},
      {"bookinfo", book, false, true, bookFloor},
      {"bookinfo-long", longBook, false, true, longFloor},
      {"lastline", lastLinePage(), false, true, band},
  };
  const Column columns[] = {
      {PET_HOWARD, PET_FRAME_STAND, 0, 0.0f}, {PET_HOWARD, PET_FRAME_WALK_A, 1, 0.5f},
      {PET_HOWARD, PET_FRAME_READ, 0, 1.0f},  {PET_BERNARD, PET_FRAME_SLEEP, 0, 0.2f},
      {PET_BERNARD, PET_FRAME_LOOK, 1, 0.7f}, {PET_BERNARD, PET_FRAME_TRICK, 0, 0.95f},
      {PET_BENNY, PET_FRAME_WALK_B, 0, 0.1f}, {PET_BENNY, PET_FRAME_SULK, 1, 0.45f},
      {PET_BENNY, PET_FRAME_STAND, 1, 0.85f},
  };
  constexpr int COLUMNS = static_cast<int>(sizeof(columns) / sizeof(columns[0])), GUTTER = 16;
  struct SeasonAt {
    const char* name;
    pet_season::Season season;
    int32_t day;
  };
  const SeasonAt seasons[] = {
      {"winter", pet_season::WINTER, reading_log::dayNumber(2026, 12, 14)},
      {"winter-nextday", pet_season::WINTER, reading_log::dayNumber(2026, 12, 15)},
      {"april", pet_season::SHOWERS, reading_log::dayNumber(2027, 4, 9)},
      {"none", pet_season::NONE, reading_log::dayNumber(2027, 5, 9)},
  };
  constexpr int ZOOM = 3, ZOOM_ABOVE = 96, ZOOM_BELOW = 12;
  for (const Sample& s : samples) {
    for (const SeasonAt& season : seasons) {
      const cover_scenery::Overlay o = sceneryFor(s, season.season, season.day);
      const int sheetW = COLUMNS * W + (COLUMNS + 1) * GUTTER, sheetH = H + 2 * GUTTER;
      std::vector<uint8_t> sheet(static_cast<size_t>(sheetW) * sheetH, 160);
      const int zoomTop = std::max(0, s.floor.row - ZOOM_ABOVE),
                zoomRows = std::min(H, s.floor.row + ZOOM_BELOW) - zoomTop;
      const int zoomW = W * ZOOM, zoomH = COLUMNS * (zoomRows * ZOOM + GUTTER);
      std::vector<uint8_t> zoom(static_cast<size_t>(zoomW) * zoomH, 160);
      for (int c = 0; c < COLUMNS; ++c) {
        const int lo = std::max(0, s.floor.left), hi = std::max(lo, std::min(W, s.floor.right) - PET_WIDTH);
        const pet_pose pose{
            columns[c].frame, columns[c].flip,
            static_cast<int16_t>(lo + static_cast<int>(columns[c].along * static_cast<float>(hi - lo)))};
        const std::vector<uint8_t> g = grey(shown(s, o, columns[c].character, pose));
        const int left = GUTTER + c * (W + GUTTER);
        for (int y = 0; y < H; ++y) memcpy(&sheet[(GUTTER + y) * sheetW + left], &g[y * W], W);
        for (int y = 0; y < zoomRows * ZOOM; ++y) {
          for (int x = 0; x < zoomW; ++x) {
            zoom[(c * (zoomRows * ZOOM + GUTTER) + y) * zoomW + x] = g[(zoomTop + y / ZOOM) * W + x / ZOOM];
          }
        }
      }
      const std::string base = dir + "/" + s.name + "-" + season.name;
      if (!preview::writePng(base + ".png", sheet, sheetW, sheetH) ||
          !preview::writePng(base + "-zoom.png", zoom, zoomW, zoomH)) {
        fprintf(stderr, "cannot write %s\n", base.c_str());
        return 1;
      }
      printf("%s.png: rows %d to %d, key %08x\n", base.c_str(), o.first, o.floor - 1, cover_scenery::key(o));
    }
  }
  return 0;
}
