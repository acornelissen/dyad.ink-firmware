// Host round trip against the same Mbed TLS verifier the reader uses.
#include <algorithm>
#include <cassert>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "dyadink/SignedUpdate.h"
#include "network/OtaVersion.h"

using Bytes = std::vector<uint8_t>;
using esp_partition_t = Bytes;
constexpr int ESP_OK = 0;
int esp_partition_read(const Bytes* bytes, size_t offset, void* buffer, size_t count) {
  if (offset + count > bytes->size()) return -1;
  memcpy(buffer, bytes->data() + offset, count);
  return ESP_OK;
}
struct HttpDownloader {
  inline static Bytes body;
  template <typename Callback>
  static bool fetchUrl(const char*, Callback sink) {
    for (const auto& byte : body)
      if (!sink(&byte, 1)) return false;
    return true;
  }
};
#include "dyadink/OnlineUpdate.h"

Bytes readFile(const char* path) {
  std::ifstream file(path, std::ios::binary);
  assert(file);
  return {std::istreambuf_iterator<char>(file), {}};
}

int main(int argc, char** argv) {
  using namespace dyadink_update;
  assert(argc == 6);
  const auto key = readFile(argv[1]);
  auto data = readFile(argv[2]);
  auto app = readFile(argv[3]);
  Release release;
  auto valid = [&](const Bytes& feed) { return verify(feed.data(), feed.size(), key.data(), key.size(), release); };
  assert(valid(data));
  assert(release.size == app.size());
  assert(std::string(release.version) == argv[4]);
  assert(ota_version::isNewerThan(release.version, "0.2.1"));
  assert(!ota_version::isNewerThan(release.version, argv[4]));
  assert(!ota_version::isNewerThan(release.version, "65535.65535.65535"));
  const std::string digest(reinterpret_cast<char*>(release.digest), 32);
  assert(matches(&app, app.size(), digest));
  app.back() ^= 1;
  assert(!matches(&app, app.size(), digest));
  app.pop_back();
  assert(!matches(&app, release.size, digest));
  for (size_t i = 0; i < data.size(); ++i) {
    data[i] ^= 1;
    assert(!valid(data));
    data[i] ^= 1;
    assert(!valid(Bytes(data.begin(), data.begin() + i)));
  }
  if (std::string(argv[5]) == "production") {
    HttpDownloader::body = data;
    assert(fetch(release));
  } else {
    assert(!valid(readFile(argv[5])));  // correctly signed for another board
    HttpDownloader::body = data;
    assert(!fetch(release));  // test key isn't the pinned key
  }
  HttpDownloader::body.resize(maxFeedSize + 1);
  assert(!fetch(release));
}
