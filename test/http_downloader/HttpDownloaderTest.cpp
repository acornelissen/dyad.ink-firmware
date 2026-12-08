// A long or slow download outlasts a subscribed task watchdog unless the
// request feeds it. These tests count the feeds made while a request waits
// (connect, handshake, headers) and for each body chunk.
#include <cstdio>
#include <cstdlib>

#include "network/HttpDownloader.h"
#include "stubs/ResumableFetch.h"

namespace {
int failures = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++failures;
  }
}

void begin(bool subscribed) {
  fake::watchdogSubscribed = subscribed;
  fake::watchdogFeeds = 0;
  fake::feedsPerChunk.clear();
  fake::feedsWhileWaiting = 0;
}

void checkFeeds(const char* name, bool subscribed) {
  check(static_cast<int>(fake::feedsPerChunk.size()) == fake::kChunks, name);
  check(subscribed ? fake::feedsWhileWaiting >= fake::kWaitPolls : fake::feedsWhileWaiting == 0, name);
  for (const int feeds : fake::feedsPerChunk) {
    check(subscribed ? feeds >= 1 : feeds == 0, name);
  }
  if (!subscribed) check(fake::watchdogFeeds == 0, name);
}

void run(bool subscribed) {
  const char* const url = "http://example.test/file";

  begin(subscribed);
  check(HttpDownloader::downloadToFile(url, "/x.bin") == HttpDownloader::OK, "downloadToFile ok");
  checkFeeds("downloadToFile feeds", subscribed);

  begin(subscribed);
  check(HttpDownloader::fetchUrl(url, [](const uint8_t*, size_t) { return true; }, "", ""), "fetchUrl (resumable) ok");
  checkFeeds("fetchUrl (resumable) feeds", subscribed);

  begin(subscribed);
  check(HttpDownloader::fetchUrl(
            url, [](const uint8_t*, size_t) { return true; }, HttpDownloader::FetchOptions{}),
        "fetchUrl (options) ok");
  checkFeeds("fetchUrl (options) feeds", subscribed);

  begin(subscribed);
  check(HttpDownloader::postToFile(url, "body", "text/plain", "/y.bin") == HttpDownloader::OK, "postToFile ok");
  checkFeeds("postToFile feeds", subscribed);

  begin(subscribed);
  std::string response;
  check(HttpDownloader::postForm(url, "a=b", response), "postForm ok");
  checkFeeds("postForm feeds", subscribed);
}
}  // namespace

int main() {
  run(true);
  run(false);
  if (failures == 0) std::printf("http_downloader: all tests passed\n");
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
