// lib/News built with the device's ArduinoJson slot limit (65,535 per
// document, ARDUINOJSON_SLOT_ID_SIZE=2 as on the 32-bit ESP32).
#include <NewsStore.h>
#include <gtest/gtest.h>

#include <string>

namespace {

// An index of `count` entries with every field the plugin writes.
std::string fullIndex(size_t count) {
  std::string s = R"({"format":1,"feed":"https://slot.example/rss","items":{)";
  for (size_t k = 0; k < count; k++) {
    if (k) s += ',';
    const std::string n = std::to_string(k);
    s += "\"https://slot.example/a/" + n + "\":{\"file\":\"2026-12-24 Article " + n + ".epub\",\"title\":\"Article " +
         n + "\",\"date\":\"2026-12-24T08:00:00.000Z\",\"link\":\"https://slot.example/a/" + n +
         "\",\"read\":false,\"kept\":false,\"added\":\"2026-12-24T09:12:00.000Z\"}";
  }
  return s + "}}";
}

}  // namespace

TEST(NewsSlotTest, AFullIndexLoadsTakesNoMoreAndSaves) {
  news::FeedIndex index;
  ASSERT_EQ(index.parse(fullIndex(news::kMaxIndexEntries), "https://slot.example/rss"), news::Load::Ok);
  EXPECT_EQ(index.items().size(), news::kMaxIndexEntries);
  EXPECT_EQ(index.makeRoom(5), 0u);
  news::Str out;
  EXPECT_TRUE(index.serialize(out));
  EXPECT_FALSE(index.overflowed());
}

TEST(NewsSlotTest, PastTheSlotsFailsLoudly) {
  // About 16 slots an entry: 5,000 entries can't fit in 65,535.
  news::FeedIndex index;
  EXPECT_EQ(index.parse(fullIndex(5000), "https://slot.example/rss"), news::Load::NoMemory);
  // Added one by one, the entry that doesn't fit is reported, not dropped.
  ASSERT_TRUE(index.reset("https://slot.example/rss"));
  news::FeedItem item;
  item.title = "T";
  item.date = "2026-12-24T08:00:00.000Z";
  bool failed = false;
  for (size_t k = 0; k < 6000 && !failed; k++) {
    const std::string key = "k" + std::to_string(k);
    failed = !index.record(item, key, key + ".epub", "2026-12-24T09:00:00.000Z");
  }
  EXPECT_TRUE(failed);
  EXPECT_TRUE(index.overflowed());
}
