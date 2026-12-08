#pragma once
// Fakes of the SDK's SecureHttpClient and fetchResumable. Like the SDK, a
// request polls its abort check while it waits (connect, handshake, headers)
// and before each body read. Every request waits kWaitPolls polls, then
// delivers kChunks body chunks; fake::feedsWhileWaiting and fake::feedsPerChunk
// record the watchdog feeds made in each.
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "esp_task_wdt.h"

namespace fake {
constexpr int kChunks = 5;
constexpr size_t kChunkSize = 100;
constexpr int kWaitPolls = 3;
inline std::vector<int> feedsPerChunk;
inline int feedsWhileWaiting = 0;
}  // namespace fake

namespace freeink {

class SecureHttpClient {
 public:
  using DataCallback = std::function<bool(const uint8_t*, size_t)>;
  using AbortCallback = std::function<bool()>;

  bool begin(const std::string&) { return true; }
  void setTimeout(uint32_t) {}
  void setInsecure() {}
  void setUserAgent(const std::string&) {}
  void setBasicAuth(const std::string&, const std::string&) {}
  void setReserveFullRecord(bool) {}
  void addHeader(const std::string&, const std::string&) {}
  int GET(const DataCallback& onData, const AbortCallback& shouldAbort = nullptr) {
    return deliver(onData, shouldAbort);
  }
  int sendRequest(const char*, const uint8_t*, size_t, const DataCallback& onData,
                  const AbortCallback& shouldAbort = nullptr) {
    return deliver(onData, shouldAbort);
  }
  int getStatus() const { return 200; }
  bool aborted() const { return false; }
  bool hasContentLength() const { return true; }
  size_t getContentLength() const { return fake::kChunks * fake::kChunkSize; }
  std::string getHeader(const std::string&) const { return ""; }
  std::string getCombinedHeader(const char*) const { return ""; }
  static bool resolveUrl(const std::string&, const std::string&, std::string&) { return false; }

 private:
  static bool poll(const AbortCallback& shouldAbort) { return shouldAbort && shouldAbort(); }
  int deliver(const DataCallback& onData, const AbortCallback& shouldAbort) {
    const int beforeWait = fake::watchdogFeeds;
    for (int i = 0; i < fake::kWaitPolls; ++i) {
      if (poll(shouldAbort)) return -1;
    }
    fake::feedsWhileWaiting = fake::watchdogFeeds - beforeWait;
    const uint8_t data[fake::kChunkSize] = {};
    for (int i = 0; i < fake::kChunks; ++i) {
      const int before = fake::watchdogFeeds;
      if (poll(shouldAbort)) return -1;
      onData(data, sizeof(data));
      fake::feedsPerChunk.push_back(fake::watchdogFeeds - before);
    }
    return 200;
  }
};

inline std::string fetchOrigin(const std::string& url) { return url.substr(0, url.find('/', 8)); }

struct FetchOptions {
  size_t startOffset = 0;
  bool redirectToHttp = false;
};

struct FetchSink {
  std::function<bool(const uint8_t* data, size_t len)> write;
  std::function<bool()> rewind;
  std::function<void(size_t bytes, size_t total)> progress;
};

struct FetchResult {
  int status = 0;
  size_t bytes = 0;
  size_t total = 0;
  bool complete = false;
  bool stopped = false;
  bool aborted = false;
};

inline FetchResult fetchResumable(const std::string& url, const FetchOptions&,
                                  const std::function<void(SecureHttpClient&, bool)>& configure, const FetchSink& sink,
                                  const SecureHttpClient::AbortCallback& shouldAbort = nullptr) {
  SecureHttpClient http;
  http.begin(url);
  if (configure) configure(http, true);
  FetchResult result;
  result.status = http.GET(
      [&](const uint8_t* data, size_t len) {
        if (!sink.write(data, len)) return false;
        result.bytes += len;
        return true;
      },
      shouldAbort);
  result.total = result.bytes;
  result.complete = true;
  return result;
}

}  // namespace freeink
