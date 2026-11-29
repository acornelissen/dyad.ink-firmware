#pragma once

#include <cstdint>

// Where a section build spends its time, for the debug log: per page, the
// layout phases and the font cache misses; per build, its one-off costs.
// Compiled in only where LOG_DBG prints (ENABLE_SERIAL_LOG and LOG_LEVEL >= 2).
// Elsewhere every helper is an empty inline and no counter exists.
//
// Plain globals without locks: one section build runs at a time, on one task,
// and the font faults it causes run inside its calls. Time and faults count
// only while a build call is on the stack (Active), so pages drawn between
// build steps stay out of the figures.

#ifndef BUILD_TIMING_ENABLED
#if defined(ENABLE_SERIAL_LOG) && defined(LOG_LEVEL) && LOG_LEVEL >= 2
#define BUILD_TIMING_ENABLED 1
#else
#define BUILD_TIMING_ENABLED 0
#endif
#endif

#if BUILD_TIMING_ENABLED
#if __has_include(<esp_timer.h>)
#include <esp_timer.h>
#else
#include <chrono>
#endif
#endif

namespace build_timing {

// Layout phases. Build time goes to one phase at a time; a nested phase
// pauses the one around it.
enum Phase : uint8_t { OTHER, MEASURE, EXTRACT, SERIALIZE, PHASE_COUNT };

// One-off costs of a build.
enum Cost : uint8_t { DETECT_BODY_FONT, INFLATE, CSS_LOAD, COST_COUNT };

enum Fault : uint8_t { GLYPH, KERN };

// Microseconds of build time and fault counts, for one page or summed over a build.
struct PageTimes {
  uint32_t phaseUs[PHASE_COUNT] = {};
  uint32_t glyphMisses = 0;
  uint32_t glyphUs = 0;
  uint32_t kernMisses = 0;
  uint32_t kernUs = 0;
  uint32_t kernClears = 0;

  uint32_t totalUs() const {
    uint32_t sum = 0;
    for (const uint32_t us : phaseUs) sum += us;
    return sum;
  }
};

struct BuildTimes {
  PageTimes pages;  // sums over the pages taken so far
  uint32_t pageCount = 0;
  uint32_t costUs[COST_COUNT] = {};
  uint32_t activeUs = 0;  // inside build calls
  uint32_t wallMs = 0;    // since beginBuild(), idle gaps included
};

#if BUILD_TIMING_ENABLED

struct State {
  PageTimes page;
  BuildTimes build;
  int64_t buildStartUs = 0;
  int64_t activeStartUs = 0;
  int64_t phaseStartUs = 0;
  Phase phase = OTHER;
  bool active = false;
};
inline State state;

inline int64_t nowUs() {
#if __has_include(<esp_timer.h>)
  return esp_timer_get_time();
#else
  return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
#endif
}

// Charges the time since the last phase switch to the current phase.
inline void chargePhase(const int64_t now) {
  if (!state.active) return;
  state.page.phaseUs[state.phase] += static_cast<uint32_t>(now - state.phaseStartUs);
  state.phaseStartUs = now;
}
inline void chargePhase() {
  if (state.active) chargePhase(nowUs());
}

// Starts a build's figures from zero.
inline void beginBuild() {
  state.page = PageTimes{};
  state.build = BuildTimes{};
  const int64_t now = nowUs();
  state.buildStartUs = now;
  state.activeStartUs = now;
  state.phaseStartUs = now;
}

// Drops what the build counted so far from the first page: its setup is in the one-off costs.
inline void beginPages() {
  chargePhase();
  state.page = PageTimes{};
}

// The page just completed, which then starts the next page from zero.
inline PageTimes takePage() {
  chargePhase();
  const PageTimes page = state.page;
  PageTimes& sum = state.build.pages;
  for (int i = 0; i < PHASE_COUNT; ++i) sum.phaseUs[i] += page.phaseUs[i];
  sum.glyphMisses += page.glyphMisses;
  sum.glyphUs += page.glyphUs;
  sum.kernMisses += page.kernMisses;
  sum.kernUs += page.kernUs;
  sum.kernClears += page.kernClears;
  state.build.pageCount++;
  state.page = PageTimes{};
  return page;
}

// The build so far.
inline BuildTimes takeBuild() {
  BuildTimes build = state.build;
  const int64_t now = nowUs();
  if (state.active) build.activeUs += static_cast<uint32_t>(now - state.activeStartUs);
  build.wallMs = static_cast<uint32_t>((now - state.buildStartUs) / 1000);
  return build;
}

inline void noteKernClear() {
  if (state.active) state.page.kernClears++;
}

// Marks a build call (start, step); nests.
class Active {
 public:
  Active() : outer(state.active) {
    if (outer) return;
    const int64_t now = nowUs();
    state.activeStartUs = now;
    state.phaseStartUs = now;
    state.active = true;
  }
  ~Active() {
    if (outer) return;
    const int64_t now = nowUs();
    chargePhase(now);
    state.build.activeUs += static_cast<uint32_t>(now - state.activeStartUs);
    state.active = false;
  }
  Active(const Active&) = delete;
  Active& operator=(const Active&) = delete;

 private:
  bool outer;
};

// Charges build time to a phase until end() or the end of the scope.
class PhaseScope {
 public:
  explicit PhaseScope(const Phase phase) : outer(state.phase) {
    chargePhase();
    state.phase = phase;
  }
  ~PhaseScope() { end(); }
  void end() {
    if (ended) return;
    chargePhase();
    state.phase = outer;
    ended = true;
  }
  PhaseScope(const PhaseScope&) = delete;
  PhaseScope& operator=(const PhaseScope&) = delete;

 private:
  Phase outer;
  bool ended = false;
};

// Adds the scope's duration to a one-off cost of the build.
class CostScope {
 public:
  explicit CostScope(const Cost cost) : cost(cost), counting(state.active), startUs(counting ? nowUs() : 0) {}
  ~CostScope() {
    if (counting) state.build.costUs[cost] += static_cast<uint32_t>(nowUs() - startUs);
  }
  CostScope(const CostScope&) = delete;
  CostScope& operator=(const CostScope&) = delete;

 private:
  Cost cost;
  bool counting;
  int64_t startUs;
};

// Counts one font cache miss and its duration against the current page.
class FaultScope {
 public:
  explicit FaultScope(const Fault fault) : fault(fault), counting(state.active), startUs(counting ? nowUs() : 0) {}
  ~FaultScope() {
    if (!counting) return;
    const auto us = static_cast<uint32_t>(nowUs() - startUs);
    if (fault == GLYPH) {
      state.page.glyphMisses++;
      state.page.glyphUs += us;
    } else {
      state.page.kernMisses++;
      state.page.kernUs += us;
    }
  }
  FaultScope(const FaultScope&) = delete;
  FaultScope& operator=(const FaultScope&) = delete;

 private:
  Fault fault;
  bool counting;
  int64_t startUs;
};

#else

inline void beginBuild() {}
inline void beginPages() {}
inline PageTimes takePage() { return {}; }
inline BuildTimes takeBuild() { return {}; }
inline void noteKernClear() {}

class Active {
 public:
  Active() {}
};

class PhaseScope {
 public:
  explicit PhaseScope(Phase) {}
  void end() {}
};

class CostScope {
 public:
  explicit CostScope(Cost) {}
};

class FaultScope {
 public:
  explicit FaultScope(Fault) {}
};

#endif

}  // namespace build_timing
