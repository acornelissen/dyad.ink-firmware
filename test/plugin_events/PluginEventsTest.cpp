// Plugin event delivery on the way into sleep, through the real drain and plugin HTTP code over a scripted
// client: every request shares the sleep time limit, and what was not delivered stays queued, in order.
#include <HalStorage.h>
#include <SecureHttpClient.h>
#include <esp_task_wdt.h>

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

#include "util/BookCacheUtils.h"
#include "util/PluginEvents.h"
#include "util/PluginHttp.h"
#include "util/PluginLocations.h"

namespace PluginLocations {
std::vector<Entry> scanPlugins() { return {{"sync", "/.crosspoint/plugins/sync", false, true, false}}; }
}  // namespace PluginLocations
void sleepImageChanged(const char*) {}

namespace {
constexpr const char* outbox = "/.crosspoint/plugins/sync/events.jsonl";

std::string queued(const std::vector<std::string>& ids, const char* event = "reader.exit") {
  std::string lines;
  for (const std::string& id : ids) lines += "{\"e\":\"" + std::string(event) + "\",\"id\":\"" + id + "\",\"ts\":0}\n";
  return lines;
}

std::string file(const char* path) {
  const auto found = fake::files.find(path);
  return found == fake::files.end() ? "" : std::string(found->second->bytes.begin(), found->second->bytes.end());
}

void setUp(const std::string& events) {
  fake::reset();
  fake::add("/.crosspoint/plugins/sync/device.json",
            "{\"events\":{\"reader.exit\":{\"request\":{\"method\":\"POST\",\"url\":\"https://plugin.test/ack\","
            "\"body\":\"{event.id}\"}},\"sleep.enter\":{\"download\":{\"url\":\"https://plugin.test/sleep.bmp\","
            "\"dest\":\"/sleep.bmp\"}}}}");
  fake::add(outbox, events);
  fake::add("/sleep.bmp", "old image");
  fake::server = [](const std::string&, const std::string&) { return std::string("{}"); };
  fake::neverFinishes = nullptr;
  fake::latencyMs = 0;
  fake::requestsStarted = 0;
  pluginevents::refreshSubscriptions();
}

// The sleep path's limits (main.cpp, SLEEP_DRAIN_LIMITS).
constexpr pluginevents::DrainLimits SLEEP_LIMITS{4, 15000};

uint32_t drainBeforeSleep() {
  const uint32_t started = millis();
  pluginevents::drain(nullptr, 4, SLEEP_LIMITS);
  return millis() - started;
}

void sleepDeliveryStopsAtItsTimeLimit() {
  constexpr uint32_t limit = SLEEP_LIMITS.maxElapsedMs;

  // The second acknowledgement never finishes: the first event is delivered, the rest wait.
  setUp(queued({"1", "2", "3", "4"}));
  int requests = 0;
  fake::neverFinishes = [&](const std::string&, const std::string&) { return ++requests == 2; };
  uint32_t took = drainBeforeSleep();
  assert(took >= limit && took < limit + 100);
  assert(fake::requestsStarted == 2);
  assert(file(outbox) == queued({"2", "3", "4"}));
  // A later drain, outside sleep, delivers them.
  fake::neverFinishes = nullptr;
  pluginevents::drain(nullptr);
  assert(fake::requestsStarted == 5 && !fake::files.count(outbox));

  // Slow acknowledgements, 12 s each: one fits in the limit, the second is cut off.
  setUp(queued({"1", "2", "3", "4"}));
  fake::latencyMs = 12000;
  took = drainBeforeSleep();
  assert(took >= limit && took < limit + 100);
  assert(file(outbox) == queued({"2", "3", "4"}));

  // A sleep image that never finishes downloading leaves the old one in place, and the event queued.
  setUp(queued({"1"}, "sleep.enter"));
  fake::neverFinishes = [](const std::string& method, const std::string&) { return method == "GET"; };
  took = drainBeforeSleep();
  assert(took >= limit && took < limit + 100);
  assert(file("/sleep.bmp") == "old image" && !fake::files.count("/sleep.bmp.part"));
  assert(file(outbox) == queued({"1"}, "sleep.enter"));

  // Without a limit, delivery runs to its end.
  setUp(queued({"1", "2"}));
  fake::latencyMs = 40000;
  pluginevents::drain(nullptr);
  assert(fake::requestsStarted == 2 && !fake::files.count(outbox));
}

void slowPluginRequestsFeedOnlySubscribedTasks() {
  fake::server = [](const std::string&, const std::string&) { return "{}"; };
  fake::neverFinishes = nullptr;
  fake::latencyMs = 50;
  String response;
  for (bool subscribed : {false, true}) {
    fake::watchdogSubscribed = subscribed;
    fake::watchdogFeeds = 0;
    assert(pluginhttp::request(nullptr, "https://plugin.test/", "GET", "", {}, response, 128) == 200);
    assert(subscribed ? fake::watchdogFeeds >= 50 : fake::watchdogFeeds == 0);
  }
  fake::watchdogSubscribed = false;
  fake::latencyMs = 0;
}
}  // namespace

int main() {
  slowPluginRequestsFeedOnlySubscribedTasks();
  sleepDeliveryStopsAtItsTimeLimit();
  std::puts("Plugin event tests passed");
}
