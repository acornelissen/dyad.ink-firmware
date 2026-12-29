#pragma once

#include "SignedUpdate.h"
#include "UpdateKey.h"

namespace dyadink_update {
// No release carries Rev B's files yet, so its check for updates fails until one does.
#if FREEINK_DYADINK_REV_B
constexpr char feedUrl[] = "https://github.com/acornelissen/dyad.ink-firmware/releases/latest/download/rev-b.ota";
constexpr char imageName[] = "/dyadink-b-";
#else
constexpr char feedUrl[] = "https://github.com/acornelissen/dyad.ink-firmware/releases/latest/download/rev-a.ota";
constexpr char imageName[] = "/dyadink-";
#endif

inline std::string imageUrl(const std::string& version) {
  return "https://github.com/acornelissen/dyad.ink-firmware/releases/download/v" + version + imageName + version +
         ".bin";
}

inline bool fetch(Release& release) {
  uint8_t bytes[maxFeedSize];
  size_t used = 0;
  const bool ok = HttpDownloader::fetchUrl(feedUrl, [&](const uint8_t* data, size_t len) {
    if (len > sizeof(bytes) - used) return false;
    memcpy(bytes + used, data, len);
    used += len;
    return true;
  });
  return ok && verify(bytes, used, publicKey, sizeof(publicKey), release);
}

// Hash the bytes read back from the inactive slot, including the ESP image trailer.
inline bool matches(const esp_partition_t* slot, size_t size, const std::string& expected) {
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  bool ok = mbedtls_sha256_starts(&ctx, 0) == 0;
  uint8_t chunk[512];
  for (size_t at = 0; ok && at < size; at += sizeof(chunk)) {
    const size_t count = std::min(sizeof(chunk), size - at);
    ok = esp_partition_read(slot, at, chunk, count) == ESP_OK && mbedtls_sha256_update(&ctx, chunk, count) == 0;
  }
  uint8_t digest[32];
  ok = ok && mbedtls_sha256_finish(&ctx, digest) == 0 && expected.size() == sizeof(digest) &&
       memcmp(digest, expected.data(), sizeof(digest)) == 0;
  mbedtls_sha256_free(&ctx);
  return ok;
}
}  // namespace dyadink_update
