#pragma once
#include <Logging.h>

#include <cassert>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "ActivityManager.h"  // for using the ActivityManager singleton
#include "ActivityResult.h"
#include "GfxRenderer.h"
#include "MappedInputManager.h"
#include "RenderLock.h"
#include "util/ScreenshotInfo.h"

class Activity {
  friend class ActivityManager;

 protected:
  std::string name;
  GfxRenderer& renderer;
  MappedInputManager& mappedInput;

  ActivityResultHandler resultHandler;
  ActivityResult result;

 public:
  explicit Activity(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput)
      : name(std::move(name)), renderer(renderer), mappedInput(mappedInput) {}
  virtual ~Activity() = default;
  virtual void onEnter();
  virtual void onExit();
  // Last chance to queue activity-owned state before sleep events are drained.
  virtual void prepareForSleep() {}
  virtual void loop() {}

  virtual void render(RenderLock&&) {}

  // If immediate is true, the update will be triggered immediately.
  // Otherwise, it will be deferred until the end of the current loop iteration.
  virtual void requestUpdate(bool immediate = false);

  // Request an immediate render and block until it completes.
  virtual void requestUpdateAndWait();

  virtual bool skipLoopDelay() { return false; }
  virtual bool preventAutoSleep() { return false; }
  // While preventAutoSleep() holds: how long the screen has only been waiting,
  // in ms. 0 means work is in progress. A screen that waits on a client gives
  // the time since it last heard from one; one that waits on keys alone gives
  // AWAITS_KEYS. A product may end a hold that has waited too long.
  // `unattended` is true when nobody can be at the device (a closed lid): a
  // client's automatic polling then does not count as hearing from it.
  static constexpr uint32_t AWAITS_KEYS = UINT32_MAX;
  virtual uint32_t autoSleepHoldWaitingMs(bool /*unattended*/) { return 0; }
  // How soon, in ms, this screen changes on its own (a message that clears),
  // or NOTHING_TIMED. A caller that waits a long time (a light sleep) uses it
  // to end the wait when the change is due.
  static constexpr uint32_t NOTHING_TIMED = UINT32_MAX;
  virtual uint32_t msUntilTimedChange() const { return NOTHING_TIMED; }
  // Exclusive storage activities suspend global controls and normal activity
  // transitions so no filesystem code races a raw SD-card owner.
  virtual bool requiresExclusiveStorageLoop() const { return false; }
  virtual bool isReaderActivity() const { return false; }
  virtual bool acceptsRemoteInput() const { return false; }
  // Returns true when the activity schedules its own forced refresh.
  virtual bool handleForcedRefresh() { return false; }
  virtual bool isHomeActivity() const { return false; }
  virtual bool handleHomeGesture() { return false; }
  // dip-q1f.16: a two-key chord, with the button chords setting on (dyad.ink).
  // True when the screen acted on it.
  enum class ButtonChord { MenuSelect, BothNext, BothPrev };
  virtual bool onButtonChord(ButtonChord) { return false; }
  // Whether the screen takes chords at all now: elsewhere the keys act alone.
  virtual bool takesButtonChords() const { return false; }
  virtual ScreenshotInfo getScreenshotInfo() const { return {}; }

  // Start a new activity without destroying the current one
  // Note: requestUpdate() will be invoked automatically once resultHandler finishes
  void startActivityForResult(std::unique_ptr<Activity>&& activity, ActivityResultHandler resultHandler);

  // Set the result to be passed back to the previous activity when this activity finishes
  void setResult(ActivityResult&& result);

  // Finish this activity and return to the previous one on the stack (if any)
  static void finish();

  // Convenience method to facilitate API transition to ActivityManager
  // TODO: remove this in near future
  static void onGoHome(HomeMenuItem item = HomeMenuItem::NONE);
  static void onSelectBook(const std::string& path);
};
