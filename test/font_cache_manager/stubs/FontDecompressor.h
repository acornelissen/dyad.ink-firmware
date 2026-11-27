#pragma once

#include <cstdint>
#include <cstdio>

#include "EpdFontFamily.h"

class FontDecompressor {
 public:
  struct PrewarmCall {
    const EpdFontData* fontData = nullptr;
    char text[32] = {};
    bool merge = false;
  };

  void clearCache() { clearCacheCount++; }
  int prewarmCache(const EpdFontData* fontData, const char* text, bool merge = false) {
    if (prewarmCallCount >= 16) return 0;
    auto& call = prewarmCalls[prewarmCallCount++];
    call.fontData = fontData;
    call.merge = merge;
    std::snprintf(call.text, sizeof(call.text), "%s", text);
    return 0;
  }
  void logStats(const char*) {}
  void resetStats() {}

  PrewarmCall prewarmCalls[16] = {};
  int prewarmCallCount = 0;
  int clearCacheCount = 0;
};
