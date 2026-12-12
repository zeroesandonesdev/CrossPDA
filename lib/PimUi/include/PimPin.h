#pragma once

// The organiser's PIN (spec pim-security, design D16): kept as a salted
// PBKDF2-SHA256 hash in settings area 7, never as the digits.
#include <cstddef>
#include <cstdint>

namespace pim::ui {

constexpr size_t kPinMinDigits = 4;
constexpr size_t kPinMaxDigits = 8;
constexpr size_t kPinSaltSize = 16;
constexpr size_t kPinHashSize = 32;
// Not yet measured on the ESP32-S3: PimService logs each hash's time.
// Stored with each hash, so a later firmware can change it for new PINs.
constexpr uint32_t kPinIterations = 10000;
constexpr uint32_t kPinMaxIterations = 100000;  // a stored count above this is unreadable

// Wrong tries (spec pim-security): kPinFreeTries are free, then each wrong
// try waits, from 30 s doubling up to 5 minutes.
constexpr uint8_t kPinFreeTries = 5;
// How long to wait after `failures` wrong tries in a row (0: none).
uint32_t pinWaitMs(uint8_t failures);
// What is left of that wait at `nowMs`, the last wrong try having been at
// `lastFailureMs` (the same clock; wraps like millis()).
uint32_t pinWaitLeftMs(uint8_t failures, uint32_t lastFailureMs, uint32_t nowMs);

struct PinHash {
  uint32_t iterations = 0;  // 0: no PIN set
  uint8_t salt[kPinSaltSize] = {};
  uint8_t hash[kPinHashSize] = {};
  bool isSet() const { return iterations != 0; }
};

// PBKDF2 with HMAC-SHA256 (RFC 8018), `outSize` bytes. mbedTLS on the
// device, a portable SHA-256 on the PC.
bool pbkdf2Sha256(const uint8_t* password, size_t passwordSize, const uint8_t* salt, size_t saltSize,
                  uint32_t iterations, uint8_t* out, size_t outSize);
// kPinMinDigits to kPinMaxDigits of '0'-'9'.
bool validPin(const char* pin, size_t length);
// The hash of a valid `pin` with `salt` (fresh random bytes for each new PIN).
bool makePinHash(const char* pin, size_t length, const uint8_t (&salt)[kPinSaltSize], PinHash& out,
                 uint32_t iterations = kPinIterations);
// True if `pin` gives `stored`'s hash; the hashes are compared in constant time.
bool checkPin(const PinHash& stored, const char* pin, size_t length);

}  // namespace pim::ui
