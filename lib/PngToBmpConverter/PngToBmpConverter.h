#pragma once

#include <HalStorage.h>

class Print;

class PngToBmpConverter {
  static bool pngFileToBmpStreamInternal(HalFile& pngFile, Print& bmpOut, int targetWidth, int targetHeight,
                                         bool oneBit, bool crop = true, bool originalThresholds = false,
                                         bool (*shouldStop)() = nullptr);

 public:
  // `shouldStop`, when given, is asked before each decoded row. Once it returns true the conversion stops and
  // returns false, as on any other failure: the caller removes what was written.
  static bool pngFileToBmpStream(HalFile& pngFile, Print& bmpOut, bool crop = true, bool originalThresholds = false,
                                 bool (*shouldStop)() = nullptr);
  static bool pngFileTo1BitBmpStreamWithSize(HalFile& pngFile, Print& bmpOut, int targetMaxWidth, int targetMaxHeight,
                                             bool (*shouldStop)() = nullptr);
};
