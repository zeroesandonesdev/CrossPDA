#pragma once

// The primitives pairing needs (docs/pim-sync-protocol.md "Pairing"). The
// firmware implements them with mbedTLS (src/device/); host tests supply
// their own, as PimMemory does.
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace pim {
namespace sync {

struct Span {
  const uint8_t* data;
  size_t size;
};

// The hash or MAC of the parts joined; false if the backend failed.
bool sha256(const Span* parts, size_t count, uint8_t out[32]);
bool hmacSha256(const uint8_t* key, size_t keyLen, const Span* parts, size_t count, uint8_t out[32]);
inline bool sha256(std::initializer_list<Span> parts, uint8_t out[32]) {
  return sha256(parts.begin(), parts.size(), out);
}
inline bool hmacSha256(const uint8_t* key, size_t keyLen, std::initializer_list<Span> parts, uint8_t out[32]) {
  return hmacSha256(key, keyLen, parts.begin(), parts.size(), out);
}
// RFC 7748: out = X25519(scalar, point). False if the backend failed.
bool x25519(const uint8_t scalar[32], const uint8_t point[32], uint8_t out[32]);
// Clears secret bytes in a way the compiler keeps.
void wipe(void* data, size_t len);

}  // namespace sync
}  // namespace pim
