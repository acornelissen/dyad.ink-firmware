#pragma once

#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace dyadink_update {
// scripts/package_update.py signs exactly these bytes (big-endian), then appends a DER signature.
#if FREEINK_DYADINK_REV_B
constexpr char target[] = "dyadink-rev-b-v1";
#else
constexpr char target[] = "dyadink-rev-a-v1";
#endif
constexpr size_t headerSize = 16 + 6 + 4 + 32;
constexpr size_t maxFeedSize = headerSize + 72;
struct Release {
  char version[18] = {};
  uint32_t size = 0;
  uint8_t digest[32] = {};
};

inline bool verify(const uint8_t* data, size_t length, const uint8_t* key, size_t keyLen, Release& out) {
  out = {};
  if (length <= headerSize || length > maxFeedSize || memcmp(data, target, 16) != 0) return false;
  uint8_t hash[32];
  mbedtls_pk_context pk;
  mbedtls_pk_init(&pk);
  const bool valid =
      mbedtls_sha256(data, headerSize, hash, 0) == 0 && mbedtls_pk_parse_public_key(&pk, key, keyLen) == 0 &&
      mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, sizeof(hash), data + headerSize, length - headerSize) == 0;
  mbedtls_pk_free(&pk);
  if (!valid) return false;
  auto word = [data](int offset) -> unsigned { return data[offset] * 256U + data[offset + 1]; };
  const uint32_t size = word(22) * 65536U + word(24);
  if (size < 14 || size > 0x640000) return false;
  snprintf(out.version, sizeof(out.version), "%u.%u.%u", word(16), word(18), word(20));
  out.size = size;
  memcpy(out.digest, data + 26, 32);
  return true;
}
}  // namespace dyadink_update
