#include "PimPin.h"

#if defined(CROSSPDA_PIM) || !defined(ARDUINO)

#include <cstring>

// The device's mbedTLS does PBKDF2 (with the SHA unit); the PC tests and the
// emulator, whose mbedTLS stand-in has no PBKDF2, use the code below.
#if defined(ARDUINO) && __has_include(<mbedtls/pkcs5.h>)
#define PIM_PIN_MBEDTLS 1
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>
#endif

namespace pim::ui {

#if defined(PIM_PIN_MBEDTLS)

bool pbkdf2Sha256(const uint8_t* password, const size_t passwordSize, const uint8_t* salt, const size_t saltSize,
                  const uint32_t iterations, uint8_t* out, const size_t outSize) {
  if (iterations == 0) return false;
  return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, password, passwordSize, salt, saltSize, iterations,
                                       static_cast<uint32_t>(outSize), out) == 0;
}

#else

namespace {

// SHA-256 (FIPS 180-4), for the PC build only.
struct Sha256 {
  uint32_t state[8];
  uint8_t block[64];
  size_t used = 0;
  uint64_t bytes = 0;

  Sha256() { reset(); }
  void reset() {
    static constexpr uint32_t kStart[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                           0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::memcpy(state, kStart, sizeof(state));
    used = 0;
    bytes = 0;
  }
  static uint32_t rotr(const uint32_t x, const int n) { return (x >> n) | (x << (32 - n)); }
  void compress() {
    static constexpr uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
      w[i] = static_cast<uint32_t>(block[i * 4]) << 24 | static_cast<uint32_t>(block[i * 4 + 1]) << 16 |
             static_cast<uint32_t>(block[i * 4 + 2]) << 8 | block[i * 4 + 3];
    }
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; ++i) {
      const uint32_t t1 = h + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
      const uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
      h = g;
      g = f;
      f = e;
      e = d + t1;
      d = c;
      c = b;
      b = a;
      a = t1 + t2;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
  }
  void update(const uint8_t* data, size_t size) {
    bytes += size;
    while (size > 0) {
      const size_t take = size < 64 - used ? size : 64 - used;
      std::memcpy(block + used, data, take);
      used += take;
      data += take;
      size -= take;
      if (used == 64) {
        compress();
        used = 0;
      }
    }
  }
  void finish(uint8_t (&out)[32]) {
    const uint64_t bits = bytes * 8;
    const uint8_t one = 0x80;
    update(&one, 1);
    const uint8_t zero = 0;
    while (used != 56) update(&zero, 1);
    uint8_t length[8];
    for (int i = 0; i < 8; ++i) length[i] = static_cast<uint8_t>(bits >> (56 - 8 * i));
    update(length, 8);
    for (int i = 0; i < 8; ++i) {
      out[i * 4] = static_cast<uint8_t>(state[i] >> 24);
      out[i * 4 + 1] = static_cast<uint8_t>(state[i] >> 16);
      out[i * 4 + 2] = static_cast<uint8_t>(state[i] >> 8);
      out[i * 4 + 3] = static_cast<uint8_t>(state[i]);
    }
  }
};

// HMAC-SHA256 with the key's inner and outer states worked out once.
struct HmacSha256 {
  Sha256 inner;
  Sha256 outer;
  HmacSha256(const uint8_t* key, size_t keySize) {
    uint8_t padded[64] = {};
    uint8_t digest[32];
    if (keySize > 64) {
      Sha256 shortened;
      shortened.update(key, keySize);
      shortened.finish(digest);
      key = digest;
      keySize = 32;
    }
    std::memcpy(padded, key, keySize);
    uint8_t pad[64];
    for (int i = 0; i < 64; ++i) pad[i] = padded[i] ^ 0x36;
    inner.update(pad, 64);
    for (int i = 0; i < 64; ++i) pad[i] = padded[i] ^ 0x5c;
    outer.update(pad, 64);
  }
  void mac(const uint8_t* data, const size_t size, const uint8_t* more, const size_t moreSize,
           uint8_t (&out)[32]) const {
    Sha256 in = inner;
    in.update(data, size);
    if (moreSize > 0) in.update(more, moreSize);
    uint8_t digest[32];
    in.finish(digest);
    Sha256 out2 = outer;
    out2.update(digest, sizeof(digest));
    out2.finish(out);
  }
};

}  // namespace

bool pbkdf2Sha256(const uint8_t* password, const size_t passwordSize, const uint8_t* salt, const size_t saltSize,
                  const uint32_t iterations, uint8_t* out, const size_t outSize) {
  if (iterations == 0) return false;
  const HmacSha256 hmac(password, passwordSize);
  size_t done = 0;
  for (uint32_t block = 1; done < outSize; ++block) {
    const uint8_t index[4] = {static_cast<uint8_t>(block >> 24), static_cast<uint8_t>(block >> 16),
                              static_cast<uint8_t>(block >> 8), static_cast<uint8_t>(block)};
    uint8_t u[32];
    hmac.mac(salt, saltSize, index, sizeof(index), u);
    uint8_t t[32];
    std::memcpy(t, u, sizeof(t));
    for (uint32_t i = 1; i < iterations; ++i) {
      hmac.mac(u, sizeof(u), nullptr, 0, u);
      for (int j = 0; j < 32; ++j) t[j] ^= u[j];
    }
    const size_t take = outSize - done < 32 ? outSize - done : 32;
    std::memcpy(out + done, t, take);
    done += take;
  }
  return true;
}

#endif  // ARDUINO

uint32_t pinWaitMs(const uint8_t failures) {
  if (failures < kPinFreeTries) return 0;
  constexpr uint32_t kFirstWaitMs = 30 * 1000;
  constexpr uint32_t kLongestWaitMs = 5 * 60 * 1000;
  const uint8_t doublings = failures - kPinFreeTries;
  if (doublings >= 4) return kLongestWaitMs;  // 30 s << 4 is past 5 minutes
  const uint32_t wait = kFirstWaitMs << doublings;
  return wait < kLongestWaitMs ? wait : kLongestWaitMs;
}

uint32_t pinWaitLeftMs(const uint8_t failures, const uint32_t lastFailureMs, const uint32_t nowMs) {
  const uint32_t wait = pinWaitMs(failures);
  const uint32_t waited = nowMs - lastFailureMs;
  return waited >= wait ? 0 : wait - waited;
}

bool lockDueAtWake(const WakeLock lock, const uint16_t minutes, const int64_t sleptAtMs, const int64_t nowMs) {
  switch (lock) {
    case WakeLock::Off:
      return false;
    case WakeLock::AfterMinutes:
      if (sleptAtMs <= 0 || nowMs <= 0 || nowMs < sleptAtMs) return true;
      return nowMs - sleptAtMs > static_cast<int64_t>(minutes) * 60 * 1000;
    case WakeLock::EveryWake:
    default:
      return true;
  }
}

bool validLockRtc(const LockRtc& rtc) {
  return rtc.magic == kLockRtcMagic && rtc.locked <= 1 && rtc.armed <= 1 && rtc.pinWaitLeftMs <= pinWaitMs(UINT8_MAX) &&
         rtc.savedAtMs >= 0;
}

uint32_t pinWaitAfterSleep(const uint32_t waitLeftMs, const int64_t savedAtMs, const int64_t nowMs) {
  if (savedAtMs <= 0 || nowMs <= 0 || nowMs < savedAtMs) return waitLeftMs;
  const int64_t slept = nowMs - savedAtMs;
  return slept >= waitLeftMs ? 0 : static_cast<uint32_t>(waitLeftMs - slept);
}

bool validPin(const char* pin, const size_t length) {
  if (pin == nullptr || length < kPinMinDigits || length > kPinMaxDigits) return false;
  for (size_t i = 0; i < length; ++i) {
    if (pin[i] < '0' || pin[i] > '9') return false;
  }
  return true;
}

bool makePinHash(const char* pin, const size_t length, const uint8_t (&salt)[kPinSaltSize], PinHash& out,
                 const uint32_t iterations) {
  if (!validPin(pin, length) || iterations == 0 || iterations > kPinMaxIterations) return false;
  PinHash made;
  made.iterations = iterations;
  std::memcpy(made.salt, salt, kPinSaltSize);
  if (!pbkdf2Sha256(reinterpret_cast<const uint8_t*>(pin), length, made.salt, kPinSaltSize, iterations, made.hash,
                    kPinHashSize)) {
    return false;
  }
  out = made;
  return true;
}

bool checkPin(const PinHash& stored, const char* pin, const size_t length) {
  if (!stored.isSet() || stored.iterations > kPinMaxIterations || !validPin(pin, length)) return false;
  uint8_t hash[kPinHashSize];
  if (!pbkdf2Sha256(reinterpret_cast<const uint8_t*>(pin), length, stored.salt, kPinSaltSize, stored.iterations, hash,
                    kPinHashSize)) {
    return false;
  }
  uint8_t difference = 0;
  for (size_t i = 0; i < kPinHashSize; ++i) difference |= static_cast<uint8_t>(hash[i] ^ stored.hash[i]);
  return difference == 0;
}

}  // namespace pim::ui

#endif  // CROSSPDA_PIM || !ARDUINO
