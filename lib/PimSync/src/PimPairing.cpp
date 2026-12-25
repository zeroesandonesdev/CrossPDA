#include "PimPairing.h"

#include <cstring>

namespace pim {
namespace sync {

namespace {

Span text(const char* s) { return {reinterpret_cast<const uint8_t*>(s), std::strlen(s)}; }

}  // namespace

bool hkdf(const uint8_t* ikm, size_t ikmLen, const uint8_t* salt, size_t saltLen, const char* info, uint8_t* out,
          size_t outLen) {
  uint8_t prk[32];
  uint8_t block[32];
  const uint8_t one = 1;
  const bool ok =
      hmacSha256(salt, saltLen, {{ikm, ikmLen}}, prk) && hmacSha256(prk, sizeof(prk), {text(info), {&one, 1}}, block);
  if (ok) std::memcpy(out, block, outLen > 32 ? 32 : outLen);
  wipe(prk, sizeof(prk));
  wipe(block, sizeof(block));
  return ok;
}

bool subKey(const uint8_t pairingKey[32], const char* info, uint8_t out[32]) {
  return hkdf(pairingKey, 32, nullptr, 0, info, out, 32);
}

bool discoveryTag(const uint8_t pairingKey[32], const uint8_t nonce[16], uint8_t out[8]) {
  uint8_t key[32];
  uint8_t mac[32];
  const bool ok = subKey(pairingKey, "CrossPDA discovery key", key) &&
                  hmacSha256(key, sizeof(key), {text("CrossPDA discover"), {nonce, 16}}, mac);
  if (ok) std::memcpy(out, mac, 8);
  wipe(key, sizeof(key));
  return ok;
}

bool commitment(const uint8_t pub[32], const uint8_t nonce[16], uint8_t out[32]) {
  return sha256({{pub, 32}, {nonce, 16}}, out);
}

bool sameBytes(const uint8_t* a, const uint8_t* b, size_t len) {
  uint8_t diff = 0;
  for (size_t i = 0; i < len; ++i) diff |= a[i] ^ b[i];
  return diff == 0;
}

bool derivePairing(const uint8_t shared[32], const PairingSide& device, const PairingSide& hub, PairingSecrets& out) {
  uint8_t any = 0;
  for (int i = 0; i < 32; ++i) any |= shared[i];
  if (any == 0) return false;
  uint8_t devCopy[8];
  uint8_t hubCopy[8];
  for (int i = 0; i < 8; ++i) {
    devCopy[i] = static_cast<uint8_t>(device.copy >> (8 * i));
    hubCopy[i] = static_cast<uint8_t>(hub.copy >> (8 * i));
  }
  const uint8_t devLen = static_cast<uint8_t>(device.nameLen);
  const uint8_t hubLen = static_cast<uint8_t>(hub.nameLen);
  const auto* devName = reinterpret_cast<const uint8_t*>(device.name);
  const auto* hubName = reinterpret_cast<const uint8_t*>(hub.name);
  // Part 0 is "CrossPDA pair code", for the code; the transcript T follows.
  const Span parts[] = {text("CrossPDA pair code"),
                        text("CrossPDA pair v1"),
                        {devCopy, 8},
                        {hubCopy, 8},
                        {&devLen, 1},
                        {devName, device.nameLen},
                        {&hubLen, 1},
                        {hubName, hub.nameLen},
                        {device.pub, 32},
                        {hub.pub, 32},
                        {device.nonce, 16},
                        {hub.nonce, 16}};
  constexpr size_t kParts = sizeof(parts) / sizeof(parts[0]);
  uint8_t codeHash[32];
  if (!sha256(parts + 1, kParts - 1, out.salt) || !sha256(parts, kParts, codeHash)) return false;
  const uint32_t first = codeHash[0] | codeHash[1] << 8 | codeHash[2] << 16 | static_cast<uint32_t>(codeHash[3]) << 24;
  out.code = first % 1000000;
  uint8_t confirmKey[32];
  const bool ok = hkdf(shared, 32, out.salt, 32, "CrossPDA pairing key", out.key, 32) &&
                  hkdf(shared, 32, out.salt, 32, "CrossPDA pairing id", out.id, 16) &&
                  subKey(out.key, "CrossPDA confirm key", confirmKey) &&
                  hmacSha256(confirmKey, 32, {text("CrossPDA device confirm"), {out.salt, 32}}, out.deviceConfirm) &&
                  hmacSha256(confirmKey, 32, {text("CrossPDA hub confirm"), {out.salt, 32}}, out.hubConfirm);
  wipe(confirmKey, sizeof(confirmKey));
  if (!ok) wipe(&out, sizeof(out));
  return ok;
}

}  // namespace sync
}  // namespace pim
