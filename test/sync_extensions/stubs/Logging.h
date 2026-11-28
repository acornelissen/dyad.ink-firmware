#pragma once

// As on the device, a log line uses its arguments; here it prints nothing.
namespace fake {
template <typename... Args>
inline void log(const Args&...) {}
}  // namespace fake
#define LOG_DBG(...) fake::log(__VA_ARGS__)
#define LOG_ERR(...) fake::log(__VA_ARGS__)
#define LOG_INF(...) fake::log(__VA_ARGS__)
