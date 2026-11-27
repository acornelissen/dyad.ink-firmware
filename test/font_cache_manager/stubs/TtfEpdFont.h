#pragma once

// Host-test stub. The real header self-gates on VectorFontSupport.h's
// CROSSPOINT_VECTOR_FONTS (PSRAM boards only). The gate is on here so the
// manager's TTF dispatch compiles; the stub only records what it is asked.
#include <cstdint>
#include <cstdio>

#define CROSSPOINT_VECTOR_FONTS 1

class TtfEpdFont {
 public:
  struct PrewarmCall {
    char text[32] = {};
    uint8_t style = 0;
    bool build = false;  // build() replaces the style's cache; addCoverage() adds to it
  };

  void clearCache() { clearCacheCount++; }
  void releaseResidentCaches() { releaseCount++; }
  bool build(const char* text, uint8_t style) { return record(text, style, true); }
  bool addCoverage(const char* text, uint8_t style) { return record(text, style, false); }

  PrewarmCall prewarmCalls[16] = {};
  int prewarmCallCount = 0;
  int clearCacheCount = 0;
  int releaseCount = 0;

 private:
  bool record(const char* text, uint8_t style, bool build) {
    if (prewarmCallCount >= 16) return false;
    auto& call = prewarmCalls[prewarmCallCount++];
    std::snprintf(call.text, sizeof(call.text), "%s", text);
    call.style = style;
    call.build = build;
    return true;
  }
};
