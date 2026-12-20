// The real KOSync progress client against the scripted transport: both progress requests stop at a
// RequestDeadline, and getProgress refuses a reply larger than it will hold.
#include <HalMemory.h>
#include <KOReaderSyncClient.h>
#include <RequestDeadline.h>
#include <SecureHttpClient.h>
#include <esp_task_wdt.h>

#include <cassert>
#include <cstdio>
#include <string>

namespace {
const std::string reply =
    "{\"document\":\"doc\",\"progress\":\"/body/DocFragment[12]/body/div/p[3]/text().0\",\"percentage\":0.5,"
    "\"device\":\"KOReader\",\"device_id\":\"0123456789abcdef0123456789abcdef\",\"timestamp\":1700000000}";

KOReaderProgress upload() {
  KOReaderProgress progress{};
  progress.document = "doc";
  progress.progress = "/body/p[1]";
  progress.percentage = 0.5f;
  return progress;
}

void slowSyncRequestsFeedOnlySubscribedTasks() {
  fake::server = [](const std::string&, const std::string&, const std::string&) { return reply; };
  fake::latencyMs = 50;
  KOReaderProgress progress{};
  for (bool subscribed : {false, true}) {
    fake::watchdogSubscribed = subscribed;
    const auto check = [subscribed](auto send) {
      fake::watchdogFeeds = 0;
      assert(send() == KOReaderSyncClient::OK);
      assert(subscribed ? fake::watchdogFeeds >= 50 : fake::watchdogFeeds == 0);
    };
    check(KOReaderSyncClient::authenticate);
    check(KOReaderSyncClient::createUser);
    check([&] { return KOReaderSyncClient::getProgress("doc", progress); });
    check([] { return KOReaderSyncClient::updateProgress(upload()); });
  }
  fake::watchdogSubscribed = false;
  fake::latencyMs = 0;
}

void progressRepliesAreBounded() {
  fake::neverFinishes = nullptr;
  KOReaderProgress progress{};
  fake::server = [](const std::string& method, const std::string& url, const std::string&) -> std::string {
    assert(method == "GET" && url.find("/syncs/progress/doc") != std::string::npos);
    return reply;
  };
  assert(KOReaderSyncClient::getProgress("doc", progress) == KOReaderSyncClient::OK);
  assert(progress.percentage == 0.5f && progress.device == "KOReader");

  // Past the cap the reply is refused, whatever it holds.
  fake::server = [](const std::string&, const std::string&, const std::string&) -> std::string {
    return "{\"progress\":\"" + std::string(9000, 'x') + "\",\"percentage\":0.5}";
  };
  assert(KOReaderSyncClient::getProgress("doc", progress) == KOReaderSyncClient::SERVER_ERROR);
  // An error page is not read, so its size does not matter.
  fake::status = 404;
  fake::server = [](const std::string&, const std::string&, const std::string&) -> std::string {
    return std::string(20000, '<');
  };
  assert(KOReaderSyncClient::getProgress("doc", progress) == KOReaderSyncClient::NOT_FOUND);
  fake::status = 200;
}

void progressRequestsStopAtTheDeadline() {
  constexpr uint32_t limit = 1000;
  fake::server = [](const std::string&, const std::string&, const std::string&) -> std::string { return "{}"; };
  fake::neverFinishes = [](const std::string&, const std::string&) { return true; };
  KOReaderProgress progress{};
  {
    const RequestDeadline deadline(limit);
    const uint32_t started = millis();
    assert(KOReaderSyncClient::getProgress("doc", progress) == KOReaderSyncClient::NETWORK_ERROR);
    assert(millis() - started >= limit && millis() - started < limit + 100);
    // Once it has passed, a request fails before it starts.
    const int requestsBefore = fake::requestsStarted;
    assert(KOReaderSyncClient::updateProgress(upload()) == KOReaderSyncClient::NETWORK_ERROR);
    assert(fake::requestsStarted == requestsBefore);
  }
  {
    // The reply's status came before it stalled, so the upload counts; only its body is cut off.
    const RequestDeadline deadline(limit);
    const uint32_t started = millis();
    assert(KOReaderSyncClient::updateProgress(upload()) == KOReaderSyncClient::OK);
    assert(millis() - started >= limit && millis() - started < limit + 100);
  }
  // Without a deadline a request runs to its end.
  fake::neverFinishes = nullptr;
  assert(KOReaderSyncClient::updateProgress(upload()) == KOReaderSyncClient::OK);
}
}  // namespace

int main() {
  fake::syncHeap = 100000;  // room for TLS
  slowSyncRequestsFeedOnlySubscribedTasks();
  progressRepliesAreBounded();
  progressRequestsStopAtTheDeadline();
  std::puts("KOReader sync client tests passed");
}
