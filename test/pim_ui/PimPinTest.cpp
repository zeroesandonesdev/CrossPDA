#include <PimPin.h>
#include <PimSettings.h>
#include <PimWakeLock.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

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

// Spec pim-security "Lock on wake": 15 minutes, a 1-hour sleep locks and a 2-minute one doesn't.
TEST(PimPin, LockOnWake) {
  constexpr int64_t kSlept = 1765000000000;  // UTC ms
  constexpr int64_t kMinute = 60 * 1000;
  EXPECT_FALSE(lockDueAtWake(WakeLock::Off, 15, kSlept, kSlept + 60 * kMinute));
  EXPECT_TRUE(lockDueAtWake(WakeLock::EveryWake, 15, kSlept, kSlept + 1));
  EXPECT_TRUE(lockDueAtWake(WakeLock::AfterMinutes, 15, kSlept, kSlept + 60 * kMinute));
  EXPECT_FALSE(lockDueAtWake(WakeLock::AfterMinutes, 15, kSlept, kSlept + 2 * kMinute));
  // More than the minutes chosen.
  EXPECT_FALSE(lockDueAtWake(WakeLock::AfterMinutes, 15, kSlept, kSlept + 15 * kMinute));
  EXPECT_TRUE(lockDueAtWake(WakeLock::AfterMinutes, 15, kSlept, kSlept + 15 * kMinute + 1));
  // A clock unknown on either side, or moved back, locks.
  EXPECT_TRUE(lockDueAtWake(WakeLock::AfterMinutes, 15, 0, kSlept));
  EXPECT_TRUE(lockDueAtWake(WakeLock::AfterMinutes, 15, kSlept, 0));
  EXPECT_TRUE(lockDueAtWake(WakeLock::AfterMinutes, 15, kSlept, kSlept - kMinute));
}

// The PIN wait across sleep: the time asleep comes off only on a known clock.
TEST(PimPin, WaitAfterSleep) {
  constexpr int64_t kSaved = 1765000000000;
  EXPECT_EQ(pinWaitAfterSleep(30000, kSaved, kSaved + 10000), 20000u);
  EXPECT_EQ(pinWaitAfterSleep(30000, kSaved, kSaved + 30000), 0u);
  EXPECT_EQ(pinWaitAfterSleep(30000, kSaved, kSaved + 3600000), 0u);
  EXPECT_EQ(pinWaitAfterSleep(30000, 0, kSaved), 30000u);
  EXPECT_EQ(pinWaitAfterSleep(30000, kSaved, 0), 30000u);
  EXPECT_EQ(pinWaitAfterSleep(30000, kSaved, kSaved - 1), 30000u);
  EXPECT_EQ(pinWaitAfterSleep(0, kSaved, kSaved + 1), 0u);
}

// RTC memory isn't cleared at boot: anything out of range is ignored.
TEST(PimPin, LockRtcIsChecked) {
  LockRtc rtc{};
  EXPECT_FALSE(validLockRtc(rtc));
  rtc.magic = kLockRtcMagic;
  EXPECT_TRUE(validLockRtc(rtc));
  rtc.pinWaitLeftMs = pinWaitMs(UINT8_MAX);
  EXPECT_TRUE(validLockRtc(rtc));
  rtc.pinWaitLeftMs = pinWaitMs(UINT8_MAX) + 1;
  EXPECT_FALSE(validLockRtc(rtc));
  rtc.pinWaitLeftMs = 0;
  rtc.locked = 2;
  EXPECT_FALSE(validLockRtc(rtc));
  rtc.locked = 1;
  rtc.armed = 2;
  EXPECT_FALSE(validLockRtc(rtc));
  rtc.armed = 1;
  rtc.savedAtMs = -1;
  EXPECT_FALSE(validLockRtc(rtc));
}

// Area 7 tags 5-7: the wake lock, its minutes and the owner information.
TEST(PimPin, LockSettingsRoundTrip) {
  const TypingSettings defaults;
  EXPECT_EQ(defaults.wakeLock, WakeLock::Off);
  EXPECT_EQ(defaults.lockMinutes, 15);
  EXPECT_TRUE(defaults.owner.empty());
  const TypingSettings plain = decodeTyping(encodeTyping(defaults));
  EXPECT_EQ(plain.wakeLock, WakeLock::Off);
  EXPECT_EQ(plain.lockMinutes, 15);
  EXPECT_TRUE(plain.owner.empty());
  EXPECT_TRUE(plain.unknown.empty());

  TypingSettings changed;
  changed.wakeLock = WakeLock::AfterMinutes;
  changed.lockMinutes = 60;
  changed.owner = "If found please call 07700 900000";
  const TypingSettings back = decodeTyping(encodeTyping(changed));
  EXPECT_EQ(back.wakeLock, WakeLock::AfterMinutes);
  EXPECT_EQ(back.lockMinutes, 60);
  EXPECT_EQ(back.owner, "If found please call 07700 900000");
  EXPECT_TRUE(back.unknown.empty());

  // Out of range: the defaults. A long owner text is cut on a character.
  PVector<RawField> fields(3);
  fields[0].tag = 5;
  fields[0].value.assign(1, 3);
  fields[1].tag = 6;
  fields[1].value.assign({0, 0});
  fields[2].tag = 7;
  std::string longText(kOwnerInfoMax - 1, 'a');
  longText += "\xC3\xA9";  // é, across the limit
  fields[2].value.assign(longText.begin(), longText.end());
  const TypingSettings bad = decodeTyping(fields);
  EXPECT_EQ(bad.wakeLock, WakeLock::Off);
  EXPECT_EQ(bad.lockMinutes, 15);
  EXPECT_EQ(bad.owner.size(), kOwnerInfoMax - 1);
  fields[1].value.assign({0xA1, 0x05});  // 1441
  EXPECT_EQ(decodeTyping(fields).lockMinutes, 15);

  store_test::Device device;
  {
    store_test::Device::Session s(device);
    ASSERT_TRUE(saveTyping(s.store, changed));
  }
  store_test::Device::Session s(device);
  const TypingSettings loaded = loadSettings(s.store).typing;
  EXPECT_EQ(loaded.wakeLock, WakeLock::AfterMinutes);
  EXPECT_EQ(loaded.owner, "If found please call 07700 900000");
}

namespace {
LockRtc validRtc() {
  LockRtc rtc{};
  rtc.magic = kLockRtcMagic;
  return rtc;
}
TypingSettings lockedTyping(WakeLock lock) {
  TypingSettings typing;
  typing.pin.iterations = kPinIterations;
  typing.wakeLock = lock;
  return typing;
}
constexpr int64_t kNow = 1765000000000;
constexpr int64_t kMinuteMs = 60 * 1000;
}  // namespace

// Which boots open the store before the first screen.
TEST(PimWakeLock, MayBeDue) {
  LockRtc rtc{};  // invalid: power loss
  EXPECT_TRUE(lockMayBeDue(rtc, false, false));
  EXPECT_FALSE(lockMayBeDue(rtc, true, false));  // a deep-sleep wake kept RTC power
  EXPECT_FALSE(lockMayBeDue(rtc, false, true));
  rtc = validRtc();
  EXPECT_FALSE(lockMayBeDue(rtc, true, false));
  EXPECT_FALSE(lockMayBeDue(rtc, false, false));
  rtc.armed = 1;
  EXPECT_TRUE(lockMayBeDue(rtc, true, false));
  EXPECT_FALSE(lockMayBeDue(rtc, false, true));  // silent: only while locked
  rtc.armed = 0;
  rtc.locked = 1;
  EXPECT_TRUE(lockMayBeDue(rtc, true, false));
  EXPECT_TRUE(lockMayBeDue(rtc, false, true));
}

TEST(PimWakeLock, DueNow) {
  LockRtc rtc = validRtc();
  rtc.savedAtMs = kNow - 2 * kMinuteMs;
  const TypingSettings after = lockedTyping(WakeLock::AfterMinutes);
  EXPECT_FALSE(lockDueNow(rtc, after, true, kNow));
  EXPECT_TRUE(lockDueNow(rtc, after, true, kNow + 60 * kMinuteMs));
  // The locked flag locks whatever the time or setting.
  rtc.locked = 1;
  EXPECT_TRUE(lockDueNow(rtc, after, true, kNow));
  EXPECT_TRUE(lockDueNow(rtc, lockedTyping(WakeLock::Off), true, kNow));
  // The store closed, or no readable PIN: no lock.
  EXPECT_FALSE(lockDueNow(rtc, after, false, kNow));
  TypingSettings unreadable = after;
  unreadable.pin = PinHash{};
  RawField field;
  field.tag = TypingSettings::kPinTag;
  field.value.assign(3, 0);
  unreadable.unknown.push_back(field);
  ASSERT_TRUE(unreadable.hasPin());
  EXPECT_FALSE(lockDueNow(rtc, unreadable, true, kNow));
  // An invalid record has no sleep start: after-minutes and every-wake lock, off doesn't.
  const LockRtc invalid{};
  EXPECT_TRUE(lockDueNow(invalid, after, true, kNow));
  EXPECT_TRUE(lockDueNow(invalid, lockedTyping(WakeLock::EveryWake), true, kNow));
  EXPECT_FALSE(lockDueNow(invalid, lockedTyping(WakeLock::Off), true, kNow));
}

// The wait is rebased on millis(), which restarts at boot.
TEST(PimWakeLock, RestorePinWait) {
  PinWait wait;
  EXPECT_FALSE(restorePinWait(LockRtc{}, kNow, 500, wait));
  EXPECT_EQ(wait.failures, 0);
  LockRtc rtc = validRtc();
  rtc.pinFailures = kPinFreeTries;  // a 30 s wait
  rtc.pinWaitLeftMs = 30000;
  rtc.savedAtMs = kNow;
  ASSERT_TRUE(restorePinWait(rtc, kNow + 10000, 500, wait));
  EXPECT_EQ(wait.failures, kPinFreeTries);
  EXPECT_EQ(pinWaitLeftMs(wait.failures, wait.lastFailureMs, 500), 20000u);
  // Clock unknown: the whole wait, even across a millis() wrap.
  ASSERT_TRUE(restorePinWait(rtc, 0, 500, wait));
  EXPECT_EQ(pinWaitLeftMs(wait.failures, wait.lastFailureMs, 500), 30000u);
  EXPECT_EQ(pinWaitLeftMs(wait.failures, wait.lastFailureMs, 1500), 29000u);
  // A saved wait longer than the count allows is cut to it.
  rtc.pinFailures = 1;
  ASSERT_TRUE(restorePinWait(rtc, kNow, 500, wait));
  EXPECT_EQ(pinWaitLeftMs(wait.failures, wait.lastFailureMs, 500), 0u);
}

// hub-sync design D13: the PIN is saved in area 13, written only when it
// changes, and read from there once that record exists.
TEST(PimPin, PinIsSavedInAreaThirteen) {
  store_test::Device device;
  store_test::Device::Session s(device);
  TypingSettings typing;
  typing.autoCapitalise = false;
  ASSERT_TRUE(saveTyping(s.store, typing));
  PVector<RawField> fields;
  EXPECT_FALSE(s.store.readSettings(kAreaSharedSecurity, fields));  // no PIN: no record by default

  ASSERT_TRUE(makePinHash("2468", 4, kSalt, typing.pin, kFew));
  ASSERT_TRUE(saveTyping(s.store, typing));
  ASSERT_TRUE(s.store.readSettings(kAreaSharedSecurity, fields));
  ASSERT_EQ(fields.size(), 1u);
  EXPECT_EQ(fields[0].tag, 1);
  EXPECT_EQ(fields[0].value.size(), 52u);
  ASSERT_TRUE(s.store.readSettings(kAreaSecurity, fields));
  for (const RawField& f : fields) EXPECT_NE(f.tag, TypingSettings::kPinTag);
  EXPECT_TRUE(checkPin(loadSettings(s.store).typing.pin, "2468", 4));
  EXPECT_FALSE(loadSettings(s.store).typing.autoCapitalise);

  // Other typing changes leave area 13 alone.
  const uint32_t size = s.store.recordSize(settingsId(kAreaSharedSecurity));
  std::vector<uint8_t> before(size);
  ASSERT_TRUE(s.store.readRecord(settingsId(kAreaSharedSecurity), before.data()));
  typing.doubleSpaceStop = false;
  ASSERT_TRUE(saveTyping(s.store, typing));
  std::vector<uint8_t> after(s.store.recordSize(settingsId(kAreaSharedSecurity)));
  ASSERT_TRUE(s.store.readRecord(settingsId(kAreaSharedSecurity), after.data()));
  EXPECT_EQ(before, after);

  // Removed: area 13 says "no PIN", which beats an area 7 copy.
  typing.replacePin(PinHash{});
  ASSERT_TRUE(saveTyping(s.store, typing));
  ASSERT_TRUE(s.store.readSettings(kAreaSharedSecurity, fields));
  EXPECT_TRUE(fields.empty());
  EXPECT_FALSE(loadSettings(s.store).typing.hasPin());
  TypingSettings withOld;
  ASSERT_TRUE(makePinHash("1357", 4, kSalt, withOld.pin, kFew));
  ASSERT_TRUE(s.store.writeSettings(kAreaSecurity, encodeTyping(withOld)));
  EXPECT_FALSE(loadSettings(s.store).typing.hasPin());
}

// An area 13 PIN that can't be read still counts: private records stay hidden.
TEST(PimPin, UnreadableAreaThirteenPinStillCounts) {
  store_test::Device device;
  store_test::Device::Session s(device);
  PVector<RawField> fields(1);
  fields[0].tag = 1;
  fields[0].value = {1, 2, 3};
  ASSERT_TRUE(s.store.writeSettings(kAreaSharedSecurity, fields));
  const TypingSettings typing = loadSettings(s.store).typing;
  EXPECT_TRUE(typing.hasPin());
  EXPECT_TRUE(typing.pinUnreadable());
  ASSERT_TRUE(saveTyping(s.store, typing));  // kept as it is
  ASSERT_TRUE(s.store.readSettings(kAreaSharedSecurity, fields));
  ASSERT_EQ(fields.size(), 1u);
  EXPECT_EQ(fields[0].value, (PVector<uint8_t>{1, 2, 3}));
}

// hub-sync 9.5: the hub reads a PIN set here and this reads one set on the
// hub. pin/device-pin.bin is area 13's field for "2580" as saveTyping writes
// it (fails if those bytes change; PIM_FIXTURES_REGENERATE=1 rewrites it);
// pin/hub-pin.bin is the hub's for "1357" (hub PinTest). Real iteration count.
TEST(PimPin, SharedPinFixtures) {
  const std::string dir = std::string(PIM_FIXTURES_DIR) + "/pin";
  {
    store_test::Device device;
    store_test::Device::Session s(device);
    TypingSettings typing;
    ASSERT_TRUE(makePinHash("2580", 4, kSalt, typing.pin));
    ASSERT_TRUE(saveTyping(s.store, typing));
    PVector<RawField> fields;
    ASSERT_TRUE(s.store.readSettings(kAreaSharedSecurity, fields));
    ASSERT_EQ(fields.size(), 1u);
    const std::vector<uint8_t> written(fields[0].value.begin(), fields[0].value.end());
    const std::string path = dir + "/device-pin.bin";
    if (std::getenv("PIM_FIXTURES_REGENERATE") != nullptr) {
      std::ofstream(path, std::ios::binary)
          .write(reinterpret_cast<const char*>(written.data()), static_cast<std::streamsize>(written.size()));
    }
    std::ifstream in(path, std::ios::binary);
    ASSERT_TRUE(in.good()) << path << " missing; run with PIM_FIXTURES_REGENERATE=1";
    const std::vector<uint8_t> stored((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(hex(stored.data(), stored.size()), hex(written.data(), written.size()))
        << "the device's PIN form changed; regenerate only after a deliberate change";
  }

  std::ifstream in(dir + "/hub-pin.bin", std::ios::binary);
  ASSERT_TRUE(in.good());
  const std::vector<uint8_t> hubPin((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  store_test::Device device;
  store_test::Device::Session s(device);
  PVector<RawField> fields(1);
  fields[0].tag = 1;
  fields[0].value.assign(hubPin.begin(), hubPin.end());
  ASSERT_TRUE(s.store.writeSettings(kAreaSharedSecurity, fields));
  const TypingSettings typing = loadSettings(s.store).typing;
  ASSERT_TRUE(typing.hasPin());
  EXPECT_FALSE(typing.pinUnreadable());
  EXPECT_EQ(typing.pin.iterations, kPinIterations);
  EXPECT_TRUE(checkPin(typing.pin, "1357", 4));
  EXPECT_FALSE(checkPin(typing.pin, "1358", 4));
}
