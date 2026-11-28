#pragma once
#include <Arduino.h>

#include <cassert>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace fake {
// Answers each request with the body it returns, as HTTP 200.
inline std::function<std::string(const std::string& method, const std::string& url)> server;
// A request it picks never finishes: the reply trickles in, never idle long enough to time out.
inline std::function<bool(const std::string& method, const std::string& url)> neverFinishes;
inline uint32_t latencyMs = 0;  // what each request takes on the fake clock (millis())
inline int requestsStarted = 0;
}  // namespace fake
namespace freeink {
// Polls the abort check as the SDK client does: while it connects, before a request starts, and while it
// waits for the reply.
class SecureHttpClient {
 public:
  using AbortCallback = std::function<bool()>;
  void setUserAgent(const std::string&) {}
  void setInsecure() {}
  void setTimeout(uint32_t) {}
  bool begin(const std::string& url) {
    url_ = url;
    return true;
  }
  bool connect(const AbortCallback& shouldAbort) { return !(shouldAbort && shouldAbort()); }
  void addHeader(const std::string&, const std::string&) {}
  template <typename Sink>
  int sendRequest(const char* method, const uint8_t*, size_t, Sink sink, const AbortCallback& shouldAbort = nullptr) {
    complete_ = false;
    const auto aborted = [&] { return shouldAbort && shouldAbort(); };
    if (aborted()) return -1;
    ++fake::requestsStarted;
    // One fake millisecond a pass: a deadline's check reads millis() once, or the loop does.
    for (uint32_t waited = 0; waited < fake::latencyMs; ++waited) {
      if (!shouldAbort)
        millis();
      else if (aborted())
        return -1;
    }
    if (fake::neverFinishes && fake::neverFinishes(method, url_)) {
      const uint32_t started = millis();
      sink(reinterpret_cast<const uint8_t*>("x"), 1);
      while (!aborted()) assert(millis() - started < 3600000 && "a request ran on with no limit");
      return 200;
    }
    const std::string response = fake::server(method, url_);
    if (!response.empty() && !sink(reinterpret_cast<const uint8_t*>(response.data()), response.size())) return 200;
    complete_ = true;
    return 200;
  }
  bool responseComplete() const { return complete_; }
  int getStatus() const { return 200; }
  bool hasContentLength() const { return false; }
  size_t getContentLength() const { return 0; }
  std::string getHeader(const std::string&) const { return ""; }
  std::vector<std::pair<std::string, std::string>> getHeaders() const { return {}; }

 private:
  std::string url_;
  bool complete_ = false;
};
}  // namespace freeink
