#include "PimIds.h"

namespace pim {

namespace {

constexpr uint64_t kMaxTimeMs = (uint64_t{1} << 48) - 1;
constexpr char kHexDigits[] = "0123456789abcdef";

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

}  // namespace

RecordId newRecordId(RandomSource& random) {
  RecordId id{};
  for (;;) {
    random.fill(id.data(), id.size());
    for (uint8_t b : id) {
      if (b != 0) return id;
    }
  }
}

CopyId newCopyId(RandomSource& random) {
  for (;;) {
    uint8_t bytes[8];
    random.fill(bytes, sizeof(bytes));
    CopyId id = 0;
    for (int i = 0; i < 8; ++i) id |= static_cast<CopyId>(bytes[i]) << (8 * i);
    if (id != 0) return id;
  }
}

RecordIdText toHex(const RecordId& id) {
  RecordIdText text{};
  for (size_t i = 0; i < id.size(); ++i) {
    text[2 * i] = kHexDigits[id[i] >> 4];
    text[2 * i + 1] = kHexDigits[id[i] & 0x0F];
  }
  text[32] = '\0';
  return text;
}

bool parseHex(const char* text, RecordId& out) {
  if (text == nullptr) return false;
  RecordId id{};
  for (size_t i = 0; i < id.size(); ++i) {
    const int hi = hexValue(text[2 * i]);
    if (hi < 0) return false;
    const int lo = hexValue(text[2 * i + 1]);
    if (lo < 0) return false;
    id[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  if (text[32] != '\0') return false;
  out = id;
  return true;
}

void VersionClock::observe(uint64_t version) {
  if ((version >> 16) >= kMaxTimeMs) return;
  if (version > lastVersion) lastVersion = version;
}

uint64_t VersionClock::next() {
  const int64_t now = clock.nowMs();
  uint64_t nowMs = now > 0 ? static_cast<uint64_t>(now) : 0;
  if (nowMs >= kMaxTimeMs) nowMs = kMaxTimeMs - 1;
  const uint64_t lastMs = lastVersion >> 16;
  if (nowMs > lastMs) {
    lastVersion = nowMs << 16;
  } else {
    // Clock unknown, unchanged or set back: count on from the last version.
    // A full counter carries into the time part, i.e. moves time on by 1 ms.
    ++lastVersion;
  }
  return lastVersion;
}

}  // namespace pim
