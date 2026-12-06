#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "PimEntry.h"

using pim::DecodeResult;
using pim::Entry;
using pim::Field;

namespace {

Field textField(uint16_t tag, const std::string& s) { return Field{tag, {s.begin(), s.end()}}; }

Entry sampleEntry() {
  Entry e;
  e.type = 0x10;
  e.flags = 0;
  for (size_t i = 0; i < e.id.size(); ++i) e.id[i] = static_cast<uint8_t>(0xA0 + i);
  e.origin = 0x0102030405060708ull;
  e.version = 0x00018F2A3B4C0001ull;
  e.fields.push_back(textField(1, "Fix fence"));
  e.fields.push_back(textField(2, "Posts: \xC3\xA9t\xC3\xA9"));  // non-ASCII kept as bytes
  e.fields.push_back(Field{5, {0x03}});
  return e;
}

void expectSame(const Entry& a, const Entry& b) {
  EXPECT_EQ(a.type, b.type);
  EXPECT_EQ(a.flags, b.flags);
  EXPECT_EQ(a.id, b.id);
  EXPECT_EQ(a.origin, b.origin);
  EXPECT_EQ(a.version, b.version);
  ASSERT_EQ(a.fields.size(), b.fields.size());
  for (size_t i = 0; i < a.fields.size(); ++i) {
    EXPECT_EQ(a.fields[i].tag, b.fields[i].tag);
    EXPECT_EQ(a.fields[i].value, b.fields[i].value);
  }
}

}  // namespace

TEST(Crc32, MatchesStandardCheckValue) {
  const std::string s = "123456789";
  EXPECT_EQ(pim::crc32(reinterpret_cast<const uint8_t*>(s.data()), s.size()), 0xCBF43926u);
  // Can be computed in pieces.
  const uint32_t part = pim::crc32(reinterpret_cast<const uint8_t*>(s.data()), 4);
  EXPECT_EQ(pim::crc32(reinterpret_cast<const uint8_t*>(s.data()) + 4, 5, part), 0xCBF43926u);
}

TEST(Entry, HeaderLayoutMatchesTheFormatDocument) {
  Entry e;
  e.type = 0x11;
  e.flags = pim::kFlagDeleted;
  e.origin = 0x0807060504030201ull;
  e.version = 0x1122334455667788ull;
  std::vector<uint8_t> out;
  ASSERT_TRUE(pim::encodeEntry(e, out));
  ASSERT_EQ(out.size(), pim::kEntryMinSize);
  EXPECT_EQ(out[0], 0xD7);
  EXPECT_EQ(out[1], 0x3A);
  EXPECT_EQ(out[2], 44);  // little-endian length
  EXPECT_EQ(out[6], 0x11);
  EXPECT_EQ(out[7], 0x01);
  EXPECT_EQ(out[24], 0x01);  // origin, little-endian
  EXPECT_EQ(out[32], 0x88);  // version, little-endian
  const uint32_t crc = pim::crc32(out.data(), 40);
  EXPECT_EQ(out[40], static_cast<uint8_t>(crc));
  EXPECT_EQ(out[43], static_cast<uint8_t>(crc >> 24));
}

TEST(Entry, RoundTrip) {
  const Entry e = sampleEntry();
  std::vector<uint8_t> out;
  ASSERT_TRUE(pim::encodeEntry(e, out));
  Entry back;
  ASSERT_EQ(pim::decodeEntry(out.data(), out.size(), back), DecodeResult::Ok);
  expectSame(e, back);
}

TEST(Entry, EmptyAndLargeFieldsRoundTrip) {
  Entry e = sampleEntry();
  e.fields.push_back(Field{3, {}});
  e.fields.push_back(Field{2, std::vector<uint8_t>(512 * 1024, 0x41)});  // 512 KB body
  std::vector<uint8_t> out;
  ASSERT_TRUE(pim::encodeEntry(e, out));
  Entry back;
  ASSERT_EQ(pim::decodeEntry(out.data(), out.size(), back), DecodeResult::Ok);
  expectSame(e, back);
}

// Fields this version doesn't know are kept in order and re-encode to the same bytes.
TEST(Entry, UnknownFieldsArePreservedByteForByte) {
  Entry e = sampleEntry();
  e.fields.insert(e.fields.begin() + 1, Field{0x7FFF, {0xDE, 0xAD, 0xBE, 0xEF}});
  e.fields.push_back(Field{60000, {0x00, 0x01}});
  std::vector<uint8_t> first;
  ASSERT_TRUE(pim::encodeEntry(e, first));
  Entry back;
  ASSERT_EQ(pim::decodeEntry(first.data(), first.size(), back), DecodeResult::Ok);
  std::vector<uint8_t> second;
  ASSERT_TRUE(pim::encodeEntry(back, second));
  EXPECT_EQ(first, second);
}

TEST(Entry, DecodesFirstEntryOfABuffer) {
  std::vector<uint8_t> out;
  ASSERT_TRUE(pim::encodeEntry(sampleEntry(), out));
  const size_t firstSize = out.size();
  Entry other = sampleEntry();
  other.version += 1;
  ASSERT_TRUE(pim::encodeEntry(other, out));
  Entry back;
  ASSERT_EQ(pim::decodeEntry(out.data(), out.size(), back), DecodeResult::Ok);
  EXPECT_EQ(back.version, sampleEntry().version);
  ASSERT_EQ(pim::decodeEntry(out.data() + firstSize, out.size() - firstSize, back), DecodeResult::Ok);
  EXPECT_EQ(back.version, other.version);
}

TEST(Entry, RejectsBadCrcAtEveryByte) {
  std::vector<uint8_t> good;
  ASSERT_TRUE(pim::encodeEntry(sampleEntry(), good));
  for (size_t i = 6; i < good.size(); ++i) {  // past magic and length
    std::vector<uint8_t> bad = good;
    bad[i] ^= 0x01;
    Entry back;
    EXPECT_EQ(pim::decodeEntry(bad.data(), bad.size(), back), DecodeResult::BadCrc) << "byte " << i;
  }
}

TEST(Entry, RejectsBadMagicLengthAndTruncation) {
  std::vector<uint8_t> good;
  ASSERT_TRUE(pim::encodeEntry(sampleEntry(), good));
  Entry back;

  std::vector<uint8_t> bad = good;
  bad[0] = 0x00;
  EXPECT_EQ(pim::decodeEntry(bad.data(), bad.size(), back), DecodeResult::BadMagic);
  EXPECT_EQ(pim::decodeEntry(bad.data(), 3, back), DecodeResult::BadMagic);
  // A torn last entry can end inside the magic or length.
  for (size_t len = 0; len < 6; ++len) {
    EXPECT_EQ(pim::decodeEntry(good.data(), len, back), DecodeResult::Truncated) << "len " << len;
  }

  bad = good;
  bad[2] = 43;  // below the minimum
  bad[3] = bad[4] = bad[5] = 0;
  EXPECT_EQ(pim::decodeEntry(bad.data(), bad.size(), back), DecodeResult::BadLength);
  bad[4] = 0x10;  // 1 MiB + 44, just over the maximum
  EXPECT_EQ(pim::decodeEntry(bad.data(), bad.size(), back), DecodeResult::BadLength);

  for (size_t len = 6; len < good.size(); ++len) {  // past the length field
    EXPECT_EQ(pim::decodeEntry(good.data(), len, back), DecodeResult::Truncated) << "len " << len;
  }
}

// A field length that overruns the entry, with a recomputed (valid) CRC.
TEST(Entry, RejectsFieldsThatDontFillTheEntry) {
  std::vector<uint8_t> bytes;
  ASSERT_TRUE(pim::encodeEntry(sampleEntry(), bytes));
  bytes[40 + 2] = 0xFF;  // first field's length
  const uint32_t crc = pim::crc32(bytes.data(), bytes.size() - 4);
  for (int i = 0; i < 4; ++i) bytes[bytes.size() - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
  Entry back;
  back.type = 0x42;
  EXPECT_EQ(pim::decodeEntry(bytes.data(), bytes.size(), back), DecodeResult::BadFields);
  EXPECT_EQ(back.type, 0x42);  // output untouched on failure
}

TEST(Entry, RefusesToEncodeOverTheMaximumSize) {
  Entry e;
  e.fields.push_back(Field{2, std::vector<uint8_t>(pim::kEntryMaxSize, 0)});
  std::vector<uint8_t> out{0x55};
  EXPECT_FALSE(pim::encodeEntry(e, out));
  EXPECT_EQ(out.size(), 1u);  // nothing appended
}

TEST(Entry, LargestAllowedEntryRoundTrips) {
  Entry e;
  e.fields.push_back(
      Field{2, std::vector<uint8_t>(pim::kEntryMaxSize - pim::kEntryMinSize - pim::kFieldHeaderSize, 7)});
  std::vector<uint8_t> out;
  ASSERT_TRUE(pim::encodeEntry(e, out));
  EXPECT_EQ(out.size(), pim::kEntryMaxSize);
  e.fields[0].value.push_back(7);
  std::vector<uint8_t> tooBig;
  EXPECT_FALSE(pim::encodeEntry(e, tooBig));
}

// The no-copy path gives the header and each field's place inside the entry.
TEST(Entry, CheckAndFieldReaderReportOffsets) {
  const Entry e = sampleEntry();
  std::vector<uint8_t> out;
  ASSERT_TRUE(pim::encodeEntry(e, out));
  pim::EntryHeader header;
  ASSERT_EQ(pim::checkEntry(out.data(), out.size(), header), DecodeResult::Ok);
  EXPECT_EQ(header.size, out.size());
  EXPECT_EQ(header.type, e.type);
  EXPECT_EQ(header.id, e.id);
  EXPECT_EQ(header.version, e.version);

  pim::FieldReader reader(out.data(), header.size);
  pim::FieldRef ref;
  for (const Field& f : e.fields) {
    ASSERT_TRUE(reader.next(ref));
    EXPECT_EQ(ref.tag, f.tag);
    ASSERT_EQ(ref.length, f.value.size());
    EXPECT_TRUE(std::equal(f.value.begin(), f.value.end(), out.begin() + ref.offset));
  }
  EXPECT_FALSE(reader.next(ref));
  EXPECT_EQ(ref.offset + ref.length, header.size - 4);  // last field ends at the CRC
}
