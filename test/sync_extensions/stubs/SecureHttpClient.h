#pragma once
#include <Arduino.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <functional>
#include <string>

namespace fake {
// Returns the response body, sent with `status`; an empty body is sent as HTTP 500.
inline std::function<std::string(const std::string& method, const std::string& url, const std::string& body)> server;
inline int status = 200;
// A request it picks never finishes: the reply trickles in, never idle long enough to time out.
inline std::function<bool(const std::string& method, const std::string& url)> neverFinishes;
inline uint32_t latencyMs = 0;  // what each request takes on the fake clock (millis())
inline int requestsStarted = 0;
}  // namespace fake
namespace freeink {
class SecureHttpClient {
 public:
  void setInsecure() {}
  bool begin(const std::string& url) {
    url_ = url;
    return true;
  }
  void end() {}
  void addHeader(const std::string&, const std::string&) {}
  int GET() {
    return sendRequest("GET", nullptr, 0, [](const uint8_t*, size_t) { return true; });
  }
  template <typename Sink>
  int GET(Sink sink, const std::function<bool()>& shouldAbort) {
    return sendRequest("GET", nullptr, 0, sink, shouldAbort);
  }
  int sendRequest(const char* method, const std::string& payload) {
    return sendRequest(method, reinterpret_cast<const uint8_t*>(payload.data()), payload.size(),
                       [](const uint8_t*, size_t) { return true; });
  }
  // Polls shouldAbort as the SDK client does: before the request starts, and while it waits for its reply.
  // The reply reaches the sink in pieces; a sink that returns false stops it.
  template <typename Sink>
  int sendRequest(const char* method, const uint8_t* data, size_t length, Sink sink,
                  const std::function<bool()>& shouldAbort = nullptr) {
    complete_ = callbackAborted_ = aborted_ = false;
    const auto abort = [&] { return aborted_ = shouldAbort && shouldAbort(); };
    if (abort()) return -1;
    ++fake::requestsStarted;
    // One fake millisecond a pass: a deadline's check reads millis() once, or the loop does.
    for (uint32_t waited = 0; waited < fake::latencyMs; ++waited) {
      if (!shouldAbort)
        millis();
      else if (abort())
        return -1;
    }
    if (fake::neverFinishes && fake::neverFinishes(method, url_)) {
      const uint32_t started = millis();
      sink(reinterpret_cast<const uint8_t*>("{"), 1);
      while (!abort()) assert(millis() - started < 3600000 && "a request ran on with no limit");
      return fake::status;
    }
    const std::string response = fake::server(method, url_, std::string(reinterpret_cast<const char*>(data), length));
    if (response.empty()) return 500;
    for (size_t at = 0; at < response.size(); at += 512) {
      const size_t piece = std::min<size_t>(512, response.size() - at);
      if (!sink(reinterpret_cast<const uint8_t*>(response.data() + at), piece)) {
        callbackAborted_ = true;
        return fake::status;
      }
    }
    complete_ = true;
    return fake::status;
  }
  bool responseComplete() const { return complete_; }
  bool aborted() const { return aborted_; }
  bool callbackAborted() const { return callbackAborted_; }

 private:
  std::string url_;
  bool complete_ = false;
  bool aborted_ = false;
  bool callbackAborted_ = false;
};
}  // namespace freeink
