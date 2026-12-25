#pragma once

// Pairing maths and discovery tags (docs/pim-sync-protocol.md "Pairing",
// "Discovery"). Test values: test/pim_fixtures/sync/pairing.json.
#include <cstddef>
#include <cstdint>

#include "PimSyncCrypto.h"

namespace pim {
namespace sync {

// All false if the hash backend failed.
// HKDF-SHA256 (RFC 5869) for L <= 32.
bool hkdf(const uint8_t* ikm, size_t ikmLen, const uint8_t* salt, size_t saltLen, const char* info, uint8_t* out,
          size_t outLen);
// A pairing key's sub-key: "CrossPDA psk", "CrossPDA discovery key" or "CrossPDA confirm key".
bool subKey(const uint8_t pairingKey[32], const char* info, uint8_t out[32]);
// The first 8 bytes of HMAC(discovery key, "CrossPDA discover" || nonce).
bool discoveryTag(const uint8_t pairingKey[32], const uint8_t nonce[16], uint8_t out[8]);
bool commitment(const uint8_t pub[32], const uint8_t nonce[16], uint8_t out[32]);
bool sameBytes(const uint8_t* a, const uint8_t* b, size_t len);  // constant time

// Everything both sides derive once the keys and nonces are known.
struct PairingSide {
  uint64_t copy;  // stored byte order
  const char* name;
  size_t nameLen;
  const uint8_t* pub;    // 32
  const uint8_t* nonce;  // 16
};
struct PairingSecrets {
  uint8_t salt[32];
  uint8_t key[32];
  uint8_t id[16];
  uint32_t code;  // 0..999999
  uint8_t deviceConfirm[32];
  uint8_t hubConfirm[32];
};
// False for an all-zero shared secret or a backend failure (PairCancel 3).
bool derivePairing(const uint8_t shared[32], const PairingSide& device, const PairingSide& hub, PairingSecrets& out);

}  // namespace sync
}  // namespace pim
