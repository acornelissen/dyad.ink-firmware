#include "CoverArt.h"

#include <Bitmap.h>
#include <Epub.h>
#include <HalStorage.h>
#include <Logging.h>

#include <memory>
#include <new>

namespace cover_art {

std::string framePath(const Epub& epub, const cover_frame::Fit fit) {
  return epub.getCachePath() + (fit == cover_frame::Fit::Fill ? "/cover_lcd_fill.bin" : "/cover_lcd_fit.bin");
}

bool ensureFrame(const Epub& epub, const cover_frame::Fit fit) {
  const std::string path = framePath(epub, fit);
  {
    HalFile existing;
    if (Storage.openFileForRead("COV", path, existing) && existing.fileSize() == cover_frame::FRAME_BYTES) return true;
  }
  if (!epub.generateCoverBmp(false)) {
    LOG_DBG("COV", "No cover BMP for the cover display");
    return false;
  }
  HalFile coverFile;
  if (!Storage.openFileForRead("COV", epub.getCoverBmpPath(false), coverFile)) return false;
  Bitmap cover(coverFile);
  if (cover.parseHeaders() != BmpReaderError::Ok) return false;
  std::unique_ptr<uint8_t[]> rowBuffer(new (std::nothrow) uint8_t[cover.getRowBytes()]);
  if (!rowBuffer) return false;

  // Built beside the cache file and renamed over it, so an interrupted build
  // never leaves a frame that reads as complete.
  const std::string partPath = path + ".part";
  bool ok = false;
  {
    HalFile out;
    if (!Storage.openFileForWrite("COV", partPath, out)) return false;
    ok = cover_frame::render(
        cover.getWidth(), cover.getHeight(), fit,
        [&](const int y, uint8_t* gray) { return cover.readRowGray(y, gray, rowBuffer.get()) == BmpReaderError::Ok; },
        [&](int, const uint8_t* row) { return out.write(row, cover_frame::ROW_BYTES) == cover_frame::ROW_BYTES; });
    out.close();
  }
  if (ok) {
    Storage.remove(path.c_str());
    ok = Storage.rename(partPath.c_str(), path.c_str());
  }
  if (!ok) {
    Storage.remove(partPath.c_str());
    LOG_ERR("COV", "Cover display frame build failed");
  }
  return ok;
}

}  // namespace cover_art
