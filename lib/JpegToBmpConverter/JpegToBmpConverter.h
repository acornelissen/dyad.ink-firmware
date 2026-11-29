#pragma once

#include <HalStorage.h>

class Print;
class ZipFile;

class JpegToBmpConverter {
  static bool jpegFileToBmpStreamInternal(HalFile& jpegFile, Print& bmpOut, int targetWidth, int targetHeight,
                                          bool oneBit, bool crop = true, bool originalThresholds = false,
                                          bool (*shouldStop)() = nullptr);

 public:
  // `shouldStop`, when given, is asked between decoded blocks. Once it returns true the conversion stops and
  // returns false, as on any other failure: the caller removes what was written.
  static bool jpegFileToBmpStream(HalFile& jpegFile, Print& bmpOut, bool crop = true, bool originalThresholds = false,
                                  bool (*shouldStop)() = nullptr);
  // Convert to 1-bit BMP (black and white only, no grays) for fast home screen rendering
  static bool jpegFileTo1BitBmpStreamWithSize(HalFile& jpegFile, Print& bmpOut, int targetMaxWidth, int targetMaxHeight,
                                              bool (*shouldStop)() = nullptr);
  // JPEGDEC's decode scale (1, 2, 4 or 8) for a BMP of outWidth x outHeight: the largest reduction that leaves
  // the decoded image at least that size. Progressive JPEGs always decode at 1/8.
  static int decodeScale(int srcWidth, int srcHeight, int outWidth, int outHeight, bool progressive);
};
