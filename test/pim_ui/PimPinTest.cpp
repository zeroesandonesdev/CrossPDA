#include <PimPin.h>
#include <PimSettings.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

std::string hex(const uint8_t* bytes, size_t size) {
  static const char* digits = "0123456789abcdef";
  std::string out;
  for (size_t i = 0; i < size; ++i) {
    out += digits[bytes[i] >> 4];
    out += digits[bytes[i] & 15];
  }
  return out;
}

std::string derive(const char* password, const char* salt, uint32_t iterations, size_t size) {
  uint8_t out[64] = {};
  EXPECT_TRUE(pbkdf2Sha256(reinterpret_cast<const uint8_t*>(password), std::strlen(password),
                           reinterpret_cast<const uint8_t*>(salt), std::strlen(salt), iterations, out, size));
  return hex(out, size);
}

constexpr uint8_t kSalt[kPinSaltSize] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
constexpr uint32_t kFew = 100;  // iterations, to keep the tests fast

}  // namespace

// Published PBKDF2-HMAC-SHA256 vectors (RFC 7914 section 11, and the
// RFC 6070 inputs with SHA-256).
TEST(PimPin, Pbkdf2Sha256MatchesPublishedVectors) {
  EXPECT_EQ(derive("passwd", "salt", 1, 64),
            "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc"
            "49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783");
  EXPECT_EQ(derive("password", "salt", 1, 32), "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
  EXPECT_EQ(derive("password", "salt", 2, 32), "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
  EXPECT_EQ(derive("password", "salt", 4096, 32), "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
  EXPECT_EQ(derive("passwordPASSWORDpassword", "saltSALTsaltSALTsaltSALTsaltSALTsalt", 4096, 40),
            "348c89dbcbd32b2f32d814b8116e84cf2b17347ebc1800181c4e2a1fb8dd53e1c635518c7dac47e9");
}

TEST(PimPin, OnlyFourToEightDigitsArePins) {
  EXPECT_TRUE(validPin("1234", 4));
  EXPECT_TRUE(validPin("12345678", 8));
  EXPECT_FALSE(validPin("123", 3));
  EXPECT_FALSE(validPin("123456789", 9));
  EXPECT_FALSE(validPin("12a4", 4));
  EXPECT_FALSE(validPin(nullptr, 4));
}

TEST(PimPin, HashChecksOnlyTheRightPin) {
  PinHash stored;
  EXPECT_FALSE(stored.isSet());
  EXPECT_FALSE(checkPin(stored, "1234", 4));  // no PIN set
  ASSERT_TRUE(makePinHash("2580", 4, kSalt, stored, kFew));
  EXPECT_TRUE(stored.isSet());
  EXPECT_EQ(stored.iterations, kFew);
  EXPECT_TRUE(checkPin(stored, "2580", 4));
  EXPECT_FALSE(checkPin(stored, "2581", 4));
  EXPECT_FALSE(checkPin(stored, "25800", 5));
  EXPECT_FALSE(checkPin(stored, "258", 3));

  // Another salt gives another hash of the same PIN.
  uint8_t otherSalt[kPinSaltSize];
  std::memcpy(otherSalt, kSalt, sizeof(otherSalt));
  otherSalt[0] ^= 0xFF;
  PinHash other;
  ASSERT_TRUE(makePinHash("2580", 4, otherSalt, other, kFew));
  EXPECT_NE(std::memcmp(stored.hash, other.hash, kPinHashSize), 0);
  EXPECT_TRUE(checkPin(other, "2580", 4));

  PinHash unchanged = stored;
  EXPECT_FALSE(makePinHash("12", 2, kSalt, unchanged, kFew));  // not a PIN: left alone
  EXPECT_EQ(std::memcmp(unchanged.hash, stored.hash, kPinHashSize), 0);
}

// docs/pim-record-format.md, area 7 tag 4.
TEST(PimPin, PinRoundTripsInTheSecuritySettings) {
  TypingSettings typing;
  typing.autoCapitalise = false;
  ASSERT_TRUE(makePinHash("123456", 6, kSalt, typing.pin, kFew));
  const PVector<RawField> fields = encodeTyping(typing);
  const RawField* pin = nullptr;
  for (const RawField& f : fields) {
    if (f.tag == 4) pin = &f;
  }
  ASSERT_NE(pin, nullptr);
  ASSERT_EQ(pin->value.size(), 4 + kPinSaltSize + kPinHashSize);
  EXPECT_EQ(pin->value[0], kFew);  // u32 little-endian
  EXPECT_EQ(pin->value[4], 1);     // the salt follows

  const TypingSettings back = decodeTyping(fields);
  EXPECT_FALSE(back.autoCapitalise);
  EXPECT_TRUE(checkPin(back.pin, "123456", 6));

  // No PIN: no tag 4.
  for (const RawField& f : encodeTyping(TypingSettings{})) EXPECT_NE(f.tag, 4);

  // A wrong length or an iteration count of 0 means no PIN.
  PVector<RawField> broken = fields;
  for (RawField& f : broken) {
    if (f.tag == 4) f.value.pop_back();
  }
  EXPECT_FALSE(decodeTyping(broken).pin.isSet());
  broken = fields;
  for (RawField& f : broken) {
    if (f.tag == 4) std::memset(f.value.data(), 0, 4);
  }
  EXPECT_FALSE(decodeTyping(broken).pin.isSet());

  // Saved, it survives a restart; an unknown tag is kept beside it.
  typing.unknown.push_back(RawField{99, {7}});
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    ASSERT_TRUE(saveTyping(s.store, typing));
  }
  store_test::Device::Session s(device);
  const TypingSettings loaded = loadSettings(s.store).typing;
  EXPECT_TRUE(checkPin(loaded.pin, "123456", 6));
  ASSERT_EQ(loaded.unknown.size(), 1u);
  EXPECT_EQ(loaded.unknown[0].tag, 99);
}

// Spec pim-security: the wait after wrong tries, as PimService uses it.
TEST(PimPin, WrongTriesWaitLonger) {
  for (uint8_t failures = 0; failures < kPinFreeTries; ++failures) EXPECT_EQ(pinWaitMs(failures), 0u);
  EXPECT_EQ(pinWaitMs(5), 30u * 1000);
  EXPECT_EQ(pinWaitMs(6), 60u * 1000);
  EXPECT_EQ(pinWaitMs(7), 120u * 1000);
  EXPECT_EQ(pinWaitMs(8), 240u * 1000);
  EXPECT_EQ(pinWaitMs(9), 300u * 1000);  // 5 minutes at most
  EXPECT_EQ(pinWaitMs(255), 300u * 1000);
  EXPECT_EQ(pinWaitLeftMs(5, 1000, 1000), 30u * 1000);
  EXPECT_EQ(pinWaitLeftMs(5, 1000, 21000), 10u * 1000);
  EXPECT_EQ(pinWaitLeftMs(5, 1000, 31000), 0u);
  EXPECT_EQ(pinWaitLeftMs(4, 1000, 1000), 0u);
  EXPECT_EQ(pinWaitLeftMs(5, 0xFFFFF000u, 0x00000FFFu), 30u * 1000 - 0x1FFF);  // millis() wrapped
}

// An unreadable PIN field fails closed: kept as it is, it still counts as a
// PIN (so private records stay hidden) that no entry matches, until a new
// PIN or Remove replaces it.
TEST(PimPin, UnreadablePinFailsClosed) {
  TypingSettings typing;
  ASSERT_TRUE(makePinHash("1234", 4, kSalt, typing.pin, kFew));
  PVector<RawField> fields = encodeTyping(typing);
  for (RawField& f : fields) {
    if (f.tag == TypingSettings::kPinTag) f.value.pop_back();  // damaged
  }
  TypingSettings back = decodeTyping(fields);
  EXPECT_FALSE(back.pin.isSet());
  EXPECT_TRUE(back.pinUnreadable());
  EXPECT_TRUE(back.hasPin());
  EXPECT_FALSE(checkPin(back.pin, "1234", 4));
  // Written back unchanged.
  size_t pins = 0;
  for (const RawField& f : encodeTyping(back)) pins += f.tag == TypingSettings::kPinTag ? 1 : 0;
  EXPECT_EQ(pins, 1u);
  // An iteration count over the cap is unreadable too.
  fields = encodeTyping(typing);
  for (RawField& f : fields) {
    if (f.tag == TypingSettings::kPinTag) {
      const uint32_t tooMany = kPinMaxIterations + 1;
      for (int i = 0; i < 4; ++i) f.value[i] = static_cast<uint8_t>(tooMany >> (8 * i));
    }
  }
  EXPECT_TRUE(decodeTyping(fields).pinUnreadable());
  EXPECT_FALSE(makePinHash("1234", 4, kSalt, typing.pin, kPinMaxIterations + 1));
  // Replaced: one readable PIN; removed: no PIN at all.
  PinHash fresh;
  ASSERT_TRUE(makePinHash("5678", 4, kSalt, fresh, kFew));
  back.replacePin(fresh);
  EXPECT_FALSE(back.pinUnreadable());
  const TypingSettings again = decodeTyping(encodeTyping(back));
  EXPECT_TRUE(checkPin(again.pin, "5678", 4));
  back.replacePin(PinHash{});
  EXPECT_FALSE(back.hasPin());
  EXPECT_FALSE(decodeTyping(encodeTyping(back)).hasPin());
}
