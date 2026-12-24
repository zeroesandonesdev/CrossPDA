// lib/News's store and refresh (group 2) against the plugin: feeds.json,
// indexes, keeping and OPML must match test/news/golden/store.json (written
// by plugins/news/news-core.js), and whole refreshes run on memory.
#include <ArduinoJson.h>
#include <NewsEpub.h>
#include <NewsRefresh.h>
#include <NewsStore.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using news::Str;

namespace {

JsonDocument loadStoreGolden() {
  std::ifstream in(std::string(NEWS_GOLDEN_DIR) + "/store.json");
  std::stringstream text;
  text << in.rdbuf();
  JsonDocument doc;
  EXPECT_FALSE(deserializeJson(doc, text.str()));
  return doc;
}

std::string_view sv(JsonVariantConst v) { return news::jsonView(v); }
std::string str(const Str& s) { return std::string(s.data(), s.size()); }
std::string_view view(const Str& s) { return std::string_view(s.data(), s.size()); }

// JSON.stringify(v) of a golden value, for comparing with the store's output.
std::string compact(JsonVariantConst v) {
  Str out;
  news::writeJson(out, false, [&](news::JsonWriter& w) { w.value(v, 0); });
  return str(out);
}

std::string serialized(const news::FeedIndex& index) {
  Str out;
  EXPECT_TRUE(index.serialize(out));
  return str(out);
}

// The card, in memory. Failures can be injected.
class MemFs : public news::Fs {
 public:
  std::map<std::string, std::string> files;
  std::set<std::string> dirs{"/"};
  std::string failCreateContaining;   // create() of a path containing this fails
  int failWriteOnCreate = 0;          // the nth create()'s writes fail (1-based)
  std::string failCloseContaining;    // close() of such a path fails
  std::string failReplaceContaining;  // replace() onto such a path fails
  int creates = 0;

  news::Result read(const char* path, size_t cap, Str& out) override {
    const auto it = files.find(path);
    if (it == files.end() || it->second.size() > cap) return news::Result::Invalid;
    out.assign(it->second.data(), it->second.size());
    return news::Result::Ok;
  }
  bool exists(const char* path) override { return files.count(path) || dirs.count(path); }
  bool mkdir(const char* path) override {
    if (files.count(path)) return false;
    dirs.insert(path);
    return true;
  }
  bool remove(const char* path) override { return files.erase(path) > 0; }
  bool rmdir(const char* path) override { return dirs.erase(path) > 0; }
  bool list(const char* dir, news::Vec<Str>& names) override {
    const std::string prefix = std::string(dir) + "/";
    names.clear();
    for (const auto& f : files) {
      if (f.first.rfind(prefix, 0) == 0 && f.first.find('/', prefix.size()) == std::string::npos) {
        names.emplace_back(f.first.substr(prefix.size()).c_str());
      }
    }
    return true;
  }
  bool create(const char* path) override {
    creates++;
    if (!failCreateContaining.empty() && std::string(path).find(failCreateContaining) != std::string::npos)
      return false;
    open = path;
    files[open].clear();
    writesFail = failWriteOnCreate == creates;
    return true;
  }
  bool write(const uint8_t* data, size_t size) override {
    if (writesFail) return false;
    files[open].append(reinterpret_cast<const char*>(data), size);
    return true;
  }
  bool close() override { return failCloseContaining.empty() || open.find(failCloseContaining) == std::string::npos; }
  bool replace(const char* from, const char* to) override {
    if (!failReplaceContaining.empty() && std::string(to).find(failReplaceContaining) != std::string::npos)
      return false;
    const auto it = files.find(from);
    if (it == files.end()) return false;
    files[to] = it->second;
    files.erase(from);
    return true;
  }
  std::vector<std::string> epubs(const std::string& dir) const {
    std::vector<std::string> out;
    for (const auto& f : files) {
      if (f.first.rfind(dir + "/", 0) == 0 && f.first.size() > 5 && f.first.substr(f.first.size() - 5) == ".epub") {
        out.push_back(f.first.substr(dir.size() + 1));
      }
    }
    return out;
  }

 private:
  std::string open;
  bool writesFail = false;
};

struct Response {
  std::string body;
  std::string contentType;
  news::FetchStatus status = news::FetchStatus::Ok;
};

class FakeNet : public news::Net {
 public:
  std::map<std::string, Response> responses;
  std::vector<std::string> requested;
  bool online = true;

  bool connect() override { return online; }
  news::FetchStatus get(std::string_view url, const news::FeedEntry&, size_t cap, uint32_t, Str& body, Str& contentType,
                        int& status) override {
    requested.emplace_back(url);
    body.clear();
    contentType.clear();
    const auto it = responses.find(std::string(url));
    if (it == responses.end()) {
      status = 404;
      return news::FetchStatus::Failed;
    }
    status = 200;
    if (it->second.status != news::FetchStatus::Ok) return it->second.status;
    if (it->second.body.size() > cap) return news::FetchStatus::TooLarge;
    body.append(it->second.body.data(), it->second.body.size());
    contentType.append(it->second.contentType.data(), it->second.contentType.size());
    return news::FetchStatus::Ok;
  }
};

class FakeHost : public news::Host {
 public:
  int64_t now = 1798113600000LL;  // 2026-12-24T12:00:00.000Z
  uint32_t elapsed = 0;
  bool cancel = false;
  int64_t offset = 0;
  std::string spared;
  int64_t nowMs() override { return now; }
  uint32_t elapsedMs() override { return elapsed; }
  bool cancelled() override { return cancel; }
  bool cancelAtStatus = false;  // cancel just after the last feed
  int64_t localOffsetMs() override {
    if (cancelAtStatus) cancel = true;
    return offset;
  }
  std::string_view sparedPath() override { return spared; }
};

struct Item {
  std::string guid;
  std::string date;  // RFC 822
  std::string description = "Some text.";
  std::string content;
};

std::string rss(const std::vector<Item>& items) {
  std::string x = "<rss version=\"2.0\"><channel><title>T</title>";
  for (const Item& it : items) {
    x += "<item><title>Title " + it.guid + "</title><guid isPermaLink=\"false\">" + it.guid +
         "</guid><link>https://site.example/" + it.guid + "</link><pubDate>" + it.date + "</pubDate><description>" +
         it.description + "</description>";
    if (!it.content.empty()) x += "<content:encoded><![CDATA[" + it.content + "]]></content:encoded>";
    x += "</item>";
  }
  return x + "</channel></rss>";
}

// Item n is dated n minutes past 08:00 on 2026-12-20: higher is newer.
std::vector<Item> numbered(int from, int to) {
  std::vector<Item> items;
  for (int n = from; n <= to; n++) {
    char date[64];
    std::snprintf(date, sizeof(date), "Sun, 20 Dec 2026 %02d:%02d:00 GMT", 8 + n / 60, n % 60);
    Item item;
    item.guid = "i" + std::to_string(n);
    item.date = date;
    items.push_back(item);
  }
  return items;
}

constexpr const char* kFeedUrl = "https://feed.example/rss";
constexpr const char* kDir = "/News/Feed";

std::string feedsJson(int keep, bool fullText = false) {
  return std::string("{\"format\":1,\"keep\":") + std::to_string(keep) + ",\"feeds\":[{\"name\":\"Feed\",\"url\":\"" +
         kFeedUrl + "\",\"fullText\":" + (fullText ? "true" : "false") + ",\"folder\":\"Feed\"}]}";
}

void run(MemFs& fs, FakeNet& net, FakeHost& host, news::RunResult& result, const char* token = "app") {
  news::Buffers buffers;
  news::runRefresh(fs, net, host, token, buffers, result);
}

void loadIndex(MemFs& fs, news::FeedIndex& index) {
  ASSERT_EQ(news::loadIndex(fs, Str(kDir), kFeedUrl, index), news::Load::Ok);
}

bool entryHas(const news::FeedIndex& index, const char* key, const char* field) {
  return news::jsTruthy(index.items()[key][field]);
}

}  // namespace

// --- against the plugin's goldens -------------------------------------------------

TEST(NewsStoreTest, FeedsFilesReadAndWriteAsThePluginDoes) {
  JsonDocument g = loadStoreGolden();
  size_t n = 0;
  for (JsonObjectConst c : g["feedsFiles"].as<JsonArrayConst>()) {
    news::FeedsFile f;
    const news::Load load = f.parse(sv(c["text"]));
    const JsonObjectConst want = c["result"];
    const std::string what = std::string(sv(c["text"])).substr(0, 60);
    if (!want["error"].isNull()) {
      EXPECT_EQ(load, sv(want["error"]) == "format" ? news::Load::Newer : news::Load::Bad) << what;
      n++;
      continue;
    }
    ASSERT_EQ(load, news::Load::Ok) << what;
    EXPECT_EQ(f.keep, want["keep"].as<int>()) << what;
    EXPECT_EQ(f.ignored.size(), want["ignored"].as<size_t>()) << what;
    ASSERT_EQ(f.feeds.size(), want["feeds"].size()) << what;
    for (size_t i = 0; i < f.feeds.size(); i++) {
      const JsonObjectConst w = want["feeds"][i];
      const news::FeedEntry& e = f.feeds[i];
      EXPECT_EQ(view(e.name), sv(w["name"])) << what;
      EXPECT_EQ(view(e.url), sv(w["url"])) << what;
      EXPECT_EQ(view(e.user), sv(w["user"])) << what;
      EXPECT_EQ(view(e.password), sv(w["password"])) << what;
      EXPECT_EQ(e.fullText, w["fullText"].as<bool>()) << what;
      EXPECT_EQ(view(e.folder), sv(w["folder"])) << what;
    }
    Str out;
    ASSERT_TRUE(f.serialize(out));
    EXPECT_EQ(view(out), sv(want["serialized"])) << what;
    n++;
  }
  EXPECT_EQ(n, 11u);
}

TEST(NewsStoreTest, FoldersAndAddedFeedsMatchThePlugin) {
  JsonDocument g = loadStoreGolden();
  news::FeedsFile seq;
  const JsonArrayConst folders = g["freeFolder"]["folders"];
  for (JsonVariantConst want : folders) {
    news::FeedEntry e;
    e.folder = seq.freeFolder(sv(g["freeFolder"]["name"]));
    EXPECT_EQ(view(e.folder), sv(want));
    seq.feeds.push_back(std::move(e));
  }
  news::FeedsFile adds;
  size_t n = 0;
  for (JsonObjectConst c : g["addFeed"].as<JsonArrayConst>()) {
    const bool added = adds.add(sv(c["feed"]["name"]), sv(c["feed"]["url"]));
    EXPECT_EQ(added, c["added"].as<bool>()) << sv(c["feed"]["url"]);
    if (added) {
      EXPECT_EQ(view(adds.feeds.back().folder), sv(c["folder"]));
    }
    n++;
  }
  EXPECT_EQ(n, 8u);
  for (JsonArrayConst row : g["normalizeUrl"].as<JsonArrayConst>()) {
    EXPECT_EQ(view(news::normalizeUrl(sv(row[0]))), sv(row[1])) << sv(row[0]);
  }
  for (JsonArrayConst row : g["isArticleFile"].as<JsonArrayConst>()) {
    EXPECT_EQ(news::isArticleFile(sv(row[0])), row[1].as<bool>()) << sv(row[0]);
  }
}

TEST(NewsStoreTest, IndexesReadAsThePluginReadsThem) {
  JsonDocument g = loadStoreGolden();
  size_t n = 0;
  for (JsonObjectConst c : g["parseIndex"].as<JsonArrayConst>()) {
    news::FeedIndex index;
    const news::Load load = index.parse(sv(c["text"]), "https://idx.example/rss");
    const JsonObjectConst want = c["result"];
    if (want["error"].isNull()) {
      ASSERT_EQ(load, news::Load::Ok) << sv(c["text"]);
      EXPECT_EQ(serialized(index), compact(want["index"])) << sv(c["text"]);
    } else if (sv(want["error"]) == "format") {
      EXPECT_EQ(load, news::Load::Newer) << sv(c["text"]);
    } else {
      // JSON.parse throws (Bad), or another feed's folder.
      EXPECT_EQ(load, news::strictJson(sv(c["text"])) ? news::Load::OtherFeed : news::Load::Bad) << sv(c["text"]);
    }
    n++;
  }
  EXPECT_EQ(n, 9u);
  // Keys are only keys.
  news::FeedIndex index;
  ASSERT_EQ(index.parse(R"({"format":1,"items":{"__proto__":{"file":"p.epub"},"constructor":{}}})", "https://x/"),
            news::Load::Ok);
  EXPECT_TRUE(index.has("__proto__"));
  EXPECT_TRUE(index.has("constructor"));
  EXPECT_FALSE(index.has("toString"));
}

TEST(NewsStoreTest, KeepingMatchesThePlugin) {
  JsonDocument g = loadStoreGolden();
  const JsonArrayConst steps = g["keeping"];
  const char* const now = "2026-12-24T12:00:00.000Z";
  news::Vec<news::FeedItem> items(7);
  const char* guids[] = {"g1", "g2", "g3", "", "", "g2", "__proto__"};
  const char* titles[] = {"One", "Two", "Three", "Four", "Five", "Dup", "Proto"};
  const char* dates[] = {"2026-12-20T00:00:00.000Z", "2026-12-22T00:00:00.000Z", "",
                         "2026-12-22T00:00:00.000Z", "2026-12-21T00:00:00.000Z", "2026-12-23T00:00:00.000Z",
                         "2026-12-19T00:00:00.000Z"};
  for (size_t i = 0; i < 7; i++) {
    items[i].guid = guids[i];
    items[i].title = titles[i];
    items[i].date = dates[i];
  }
  items[3].link = "https://l.example/4";

  news::FeedIndex index;
  ASSERT_TRUE(index.reset("https://idx.example/rss"));
  news::Vec<news::NewItem> fresh;
  index.newItems(items, fresh);
  ASSERT_EQ(fresh.size(), steps[0]["keys"].size());
  for (size_t i = 0; i < fresh.size(); i++) EXPECT_EQ(view(fresh[i].key), sv(steps[0]["keys"][i]));
  for (size_t k = 0; k < fresh.size(); k++) {
    if (k < 5) {
      index.record(*fresh[k].item, view(fresh[k].key), "f" + std::to_string(k) + ".epub", now);
    } else {
      index.recordSkipped(*fresh[k].item, view(fresh[k].key), now);
    }
  }
  index.items()["g1"]["kept"] = true;
  index.items()["g2"]["file"] = "../evil.epub";
  EXPECT_EQ(serialized(index), compact(steps[1]["index"]));
  news::Vec<Str> titlesOut;
  index.latestTitles(titlesOut);
  ASSERT_EQ(titlesOut.size(), steps[1]["latest"].size());
  for (size_t i = 0; i < titlesOut.size(); i++) EXPECT_EQ(view(titlesOut[i]), sv(steps[1]["latest"][i]));

  news::Vec<Str> removed;
  index.applyKeeping(2, removed);
  ASSERT_EQ(removed.size(), steps[2]["removed"].size());
  for (size_t i = 0; i < removed.size(); i++) EXPECT_EQ(view(removed[i]), sv(steps[2]["removed"][i]));
  EXPECT_EQ(serialized(index), compact(steps[2]["index"]));

  index.newItems(items, fresh);
  EXPECT_EQ(fresh.size(), steps[3]["keys"].size());

  news::Vec<news::FeedItem> firstThree(items.begin(), items.begin() + 3);
  index.prune(firstThree);
  EXPECT_EQ(serialized(index), compact(steps[4]["index"]));
  index.latestTitles(titlesOut);
  ASSERT_EQ(titlesOut.size(), steps[4]["latest"].size());
  for (size_t i = 0; i < titlesOut.size(); i++) EXPECT_EQ(view(titlesOut[i]), sv(steps[4]["latest"][i]));

  // At most the newest 2,000 removed entries stay.
  news::FeedIndex many;
  ASSERT_TRUE(many.reset("https://idx.example/rss"));
  news::Vec<news::FeedItem> manyItems(news::kMaxRemovedEntries + 5);
  for (size_t k = 0; k < manyItems.size(); k++) {
    char date[40];
    std::snprintf(date, sizeof(date), "2026-01-01T00:00:%02u.000Z", static_cast<unsigned>(k % 60));
    manyItems[k].guid = ("m" + std::to_string(k)).c_str();
    manyItems[k].date = date;
    many.recordSkipped(manyItems[k], view(manyItems[k].guid), now);
  }
  many.prune(manyItems);
  std::vector<std::string> kept;
  const news::FeedIndex& readOnly = many;
  for (JsonPairConst kv : readOnly.items()) kept.emplace_back(news::jsonView(kv.key()));
  std::sort(kept.begin(), kept.end());
  const JsonArrayConst want = steps[5]["kept"];
  ASSERT_EQ(kept.size(), want.size());
  for (size_t i = 0; i < kept.size(); i++) EXPECT_EQ(kept[i], sv(want[i]));
}

TEST(NewsStoreTest, OpmlImportsAsThePluginDoes) {
  JsonDocument g = loadStoreGolden();
  for (JsonArrayConst row : g["opml"].as<JsonArrayConst>()) {
    news::Vec<news::OpmlFeed> found;
    ASSERT_EQ(news::parseOpml(sv(row[0]), found), news::Result::Ok);
    ASSERT_EQ(found.size(), row[1].size()) << sv(row[0]);
    for (size_t i = 0; i < found.size(); i++) {
      EXPECT_EQ(view(found[i].name), sv(row[1][i]["name"]));
      EXPECT_EQ(view(found[i].url), sv(row[1][i]["url"]));
    }
  }
  // Deduplicated by normalised URL, against the list and within the file.
  std::ifstream in(std::string(NEWS_FIXTURE_DIR) + "/feeds.opml");
  std::stringstream text;
  text << in.rdbuf();
  news::Vec<news::OpmlFeed> found;
  ASSERT_EQ(news::parseOpml(text.str(), found), news::Result::Ok);
  ASSERT_EQ(found.size(), 3u);
  news::FeedsFile feeds;
  ASSERT_TRUE(feeds.add("Mine", "https://blog.example.org/atom.xml"));
  EXPECT_EQ(news::importOpml(feeds, found), 1u);
  ASSERT_EQ(feeds.feeds.size(), 2u);
  EXPECT_EQ(view(feeds.feeds[1].name), "Example News");
}

TEST(NewsStoreTest, NumbersAndStringsAreWrittenAsJavaScriptWritesThem) {
  JsonDocument doc;
  ASSERT_FALSE(deserializeJson(
      doc, R"({"b":1,"2":0.1,"a":[1e21,1e-7,123456789012,-0.0,1.5e300,25.0],"1":"\u0001\"\\\n\u00e9\u2028","10":{}})"));
  EXPECT_EQ(compact(doc.as<JsonVariantConst>()),
            "{\"1\":\"\\u0001\\\"\\\\\\n\xc3\xa9\xe2\x80\xa8\",\"2\":0.1,\"10\":{},\"b\":1,"
            "\"a\":[1e+21,1e-7,123456789012,0,1.5e+300,25]}");
  EXPECT_TRUE(news::jsLess("\xef\xbf\xbd", "\xf0\x9f\x98\x80") == false);  // U+FFFD sorts after a surrogate pair
  EXPECT_TRUE(news::jsLess("a", "ab"));
  EXPECT_FALSE(news::jsLess("ab", "ab"));
}

// --- the feed file on the card -------------------------------------------------

TEST(NewsStoreTest, FeedFileIsFoundOrCreatedWithAManifest) {
  MemFs fs;
  EXPECT_TRUE(news::findPluginDir(fs).empty());
  news::FeedsFile feeds;
  ASSERT_EQ(news::loadFeeds(fs, Str(), feeds), news::Load::Ok);
  ASSERT_TRUE(feeds.add("A", "https://a.example/"));
  Str dir;
  ASSERT_TRUE(news::saveFeeds(fs, dir, feeds));
  EXPECT_EQ(view(dir), "/plugins/news");
  EXPECT_TRUE(fs.files.count("/plugins/news/manifest.json"));
  EXPECT_TRUE(fs.files.count("/plugins/news/feeds.json"));
  EXPECT_EQ(fs.files["/plugins/news/manifest.json"],
            "{\"name\":\"news\",\"title\":\"News\",\"description\":\"Your feeds, saved as books in "
            "/News.\",\"version\":\"0.0.0\"}\n");

  // Earlier roots win; an existing manifest is left alone.
  fs.dirs.insert("/.crosspoint/plugins/news");
  fs.files["/.crosspoint/plugins/news/manifest.json"] = "{\"name\":\"news\",\"version\":\"1.2.3\"}";
  dir = news::findPluginDir(fs);
  EXPECT_EQ(view(dir), "/.crosspoint/plugins/news");
  ASSERT_TRUE(news::saveFeeds(fs, dir, feeds));
  EXPECT_EQ(fs.files["/.crosspoint/plugins/news/manifest.json"], "{\"name\":\"news\",\"version\":\"1.2.3\"}");

  // A failed manifest leaves no folder behind.
  MemFs broken;
  broken.failCreateContaining = "manifest";
  Str none;
  EXPECT_FALSE(news::saveFeeds(broken, none, feeds));
  EXPECT_FALSE(broken.exists("/plugins/news"));
  EXPECT_TRUE(none.empty());

  // Unknown fields survive a read and write; a newer format is never written.
  MemFs keepFs;
  keepFs.dirs.insert("/plugins/news");
  keepFs.files["/plugins/news/feeds.json"] =
      R"({"format":1,"hub":{"v":2},"feeds":[{"name":"X","url":"https://x.example/","color":"red"},{"url":"gopher://y"}]})";
  Str keepDir = news::findPluginDir(keepFs);
  news::FeedsFile kept;
  ASSERT_EQ(news::loadFeeds(keepFs, keepDir, kept), news::Load::Ok);
  ASSERT_TRUE(news::saveFeeds(keepFs, keepDir, kept));
  const std::string& text = keepFs.files["/plugins/news/feeds.json"];
  EXPECT_NE(text.find("\"hub\": {\n    \"v\": 2\n  }"), std::string::npos) << text;
  EXPECT_NE(text.find("\"color\": \"red\""), std::string::npos) << text;
  EXPECT_NE(text.find("\"url\": \"gopher://y\""), std::string::npos) << text;
  keepFs.files["/plugins/news/feeds.json"] = R"({"format":2,"feeds":[]})";
  EXPECT_EQ(news::loadFeeds(keepFs, keepDir, kept), news::Load::Newer);
}

TEST(NewsStoreTest, MissingIndexFallsBackToThePart) {
  MemFs fs;
  fs.files[std::string(kDir) + "/news-index.json.part"] =
      R"({"format":1,"feed":"https://feed.example/rss","items":{"a":{"file":"a.epub"}}})";
  news::FeedIndex index;
  loadIndex(fs, index);
  EXPECT_TRUE(index.has("a"));
  // An index that can't be read is Bad, never replaced by the part.
  fs.files[std::string(kDir) + "/news-index.json"] = "{not json";
  EXPECT_EQ(news::loadIndex(fs, Str(kDir), kFeedUrl, index), news::Load::Bad);
}

// --- the lock ----------------------------------------------------------------------

TEST(NewsStoreTest, LockIsHeldOnlyWhileFreshAndOthers) {
  const int64_t now = 1798113600000LL;
  EXPECT_TRUE(news::lockHeld(R"({"started":1798113300000,"token":"plugin"})", now, "app"));   // 5 minutes
  EXPECT_FALSE(news::lockHeld(R"({"started":1798113000000,"token":"plugin"})", now, "app"));  // 10 minutes
  EXPECT_FALSE(news::lockHeld(R"({"started":1798113300000,"token":"app"})", now, "app"));
  EXPECT_FALSE(news::lockHeld(R"({"started":1798112900000,"token":"plugin"})", now, "app"));  // 11 minutes
  EXPECT_FALSE(news::lockHeld(R"({"started":1798113700000,"token":"plugin"})", now, "app"));  // in the future
  EXPECT_TRUE(news::lockHeld(R"({"started":" 1798113300000 ","token":"plugin"})", now, "app"));
  EXPECT_FALSE(news::lockHeld(R"({"token":"plugin"})", now, "app"));
  EXPECT_FALSE(news::lockHeld("garbage", now, "app"));
  EXPECT_FALSE(news::lockHeld("", now, "app"));
  EXPECT_EQ(view(news::lockText(now, "app")), R"({"started":1798113600000,"token":"app"})");
}

// --- whole refreshes ------------------------------------------------------------

namespace {

struct Card {
  MemFs fs;
  FakeNet net;
  FakeHost host;
  explicit Card(int keep, bool fullText = false) {
    fs.dirs.insert("/plugins/news");
    fs.files["/plugins/news/feeds.json"] = feedsJson(keep, fullText);
  }
  void serve(const std::vector<Item>& items) { net.responses[kFeedUrl] = {rss(items), "application/rss+xml"}; }
};

}  // namespace

TEST(NewsStoreTest, RefreshSavesArticlesOnceAcrossRuns) {
  Card c(50);
  c.serve(numbered(1, 3));
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  ASSERT_EQ(r.error, news::RunError::None);
  ASSERT_EQ(r.feeds.size(), 1u);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::None);
  EXPECT_EQ(r.added, 3u);
  EXPECT_EQ(c.fs.epubs(kDir).size(), 3u);
  EXPECT_EQ(c.fs.epubs(kDir)[0], "2026-12-20 Title i1.epub");
  EXPECT_FALSE(c.fs.exists("/plugins/news/refresh.lock"));
  EXPECT_FALSE(c.fs.exists("/News/Feed/news-index.json.part"));

  c.serve(numbered(1, 4));
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.added, 1u);
  EXPECT_EQ(c.fs.epubs(kDir).size(), 4u);
  news::FeedIndex index;
  loadIndex(c.fs, index);
  for (const char* key : {"i1", "i2", "i3", "i4"}) EXPECT_TRUE(entryHas(index, key, "file")) << key;
}

TEST(NewsStoreTest, RefreshKeepsTheNewestAndNeverKeptOnes) {
  Card c(10);
  c.serve(numbered(1, 15));
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.added, 10u);
  EXPECT_EQ(c.fs.epubs(kDir).size(), 10u);
  news::FeedIndex index;
  loadIndex(c.fs, index);
  // The five oldest were noted, not fetched.
  for (int n = 1; n <= 5; n++) {
    const std::string key = "i" + std::to_string(n);
    EXPECT_TRUE(entryHas(index, key.c_str(), "removed")) << key;
    EXPECT_FALSE(entryHas(index, key.c_str(), "file")) << key;
  }
  // Keep the oldest article on the card: it no longer counts, so three new
  // ones push out only two others.
  index.items()["i6"]["kept"] = true;
  ASSERT_TRUE(news::saveIndex(c.fs, Str(kDir), index));
  c.serve(numbered(1, 18));
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.added, 3u);
  EXPECT_EQ(r.feeds[0].removed, 2u);
  EXPECT_EQ(c.fs.epubs(kDir).size(), 11u);  // 10 plus the kept one
  loadIndex(c.fs, index);
  EXPECT_TRUE(entryHas(index, "i6", "file"));
  for (const char* key : {"i7", "i8"}) EXPECT_TRUE(entryHas(index, key, "removed")) << key;
  EXPECT_TRUE(entryHas(index, "i9", "file"));
  EXPECT_FALSE(c.fs.files.count("/News/Feed/2026-12-20 Title i7.epub"));
}

TEST(NewsStoreTest, FailedFeedKeepsItsIndex) {
  Card c(50);
  c.serve(numbered(1, 2));
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  const std::string before = c.fs.files["/News/Feed/news-index.json"];
  ASSERT_FALSE(before.empty());

  c.net.responses.clear();  // 404
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::Fetch);
  EXPECT_EQ(r.feeds[0].status, 404);
  EXPECT_EQ(c.fs.files["/News/Feed/news-index.json"], before);

  c.net.responses[kFeedUrl] = {"<html>not a feed</html>", "text/html"};
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::NotFeed);
  EXPECT_EQ(c.fs.files["/News/Feed/news-index.json"], before);

  // A folder holding another feed's index is left alone.
  c.fs.files["/News/Feed/news-index.json"] = R"({"format":1,"feed":"https://other.example/","items":{}})";
  c.serve(numbered(1, 3));
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::OtherFeed);
  EXPECT_EQ(c.fs.epubs(kDir).size(), 2u);
}

TEST(NewsStoreTest, PartialWriteIsRemovedAndEarlierArticlesIndexed) {
  Card c(50);
  c.serve(numbered(1, 3));
  // Creates: the lock taken and renewed, then one per article, newest
  // first; the third article's writes fail.
  c.fs.failWriteOnCreate = 5;
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::Write);
  EXPECT_EQ(r.added, 2u);
  const std::vector<std::string> saved = c.fs.epubs(kDir);
  ASSERT_EQ(saved.size(), 2u);
  news::FeedIndex index;
  loadIndex(c.fs, index);
  EXPECT_TRUE(entryHas(index, "i3", "file"));  // newest first
  EXPECT_TRUE(entryHas(index, "i2", "file"));
  EXPECT_FALSE(index.has("i1"));

  // A failed close counts too.
  Card d(50);
  d.serve(numbered(1, 1));
  d.fs.failCloseContaining = ".epub";
  run(d.fs, d.net, d.host, r);
  EXPECT_TRUE(d.fs.epubs(kDir).empty());
  EXPECT_NE(r.feeds[0].error, news::FeedError::None);
}

TEST(NewsStoreTest, RefreshRespectsThePluginLock) {
  Card c(50);
  c.serve(numbered(1, 2));
  const std::string held = R"({"started":1798113300000,"token":"plugin"})";  // 5 minutes ago
  c.fs.files["/plugins/news/refresh.lock"] = held;
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.error, news::RunError::Locked);
  EXPECT_TRUE(c.fs.epubs(kDir).empty());
  EXPECT_EQ(c.fs.files["/plugins/news/refresh.lock"], held);
  EXPECT_TRUE(c.net.requested.empty());

  // Stale after 10 minutes: taken over and removed at the end.
  c.fs.files["/plugins/news/refresh.lock"] = R"({"started":1798112900000,"token":"plugin"})";
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.error, news::RunError::None);
  EXPECT_EQ(r.added, 2u);
  EXPECT_FALSE(c.fs.exists("/plugins/news/refresh.lock"));
}

TEST(NewsStoreTest, RefreshReadsPluginWrittenIndexes) {
  // An index the plugin wrote (from the goldens: a "__proto__" key, a kept
  // article, a skipped item and a name keeping must never delete).
  JsonDocument g = loadStoreGolden();
  Card c(10);
  c.fs.files["/plugins/news/feeds.json"] =
      R"({"format":1,"keep":10,"feeds":[{"name":"Feed","url":"https://idx.example/rss","folder":"Feed"}]})";
  const std::string pluginIndex = compact(g["keeping"][1]["index"]);
  c.fs.files["/News/Feed/news-index.json"] = pluginIndex;
  // The items the plugin saw, plus one it hasn't.
  c.net.responses["https://idx.example/rss"] = {
      "<rss><channel>"
      "<item><guid>g1</guid><title>One</title><pubDate>2026-12-20T00:00:00Z</pubDate></item>"
      "<item><guid>g2</guid><title>Two</title><pubDate>2026-12-22T00:00:00Z</pubDate></item>"
      "<item><guid>g3</guid><title>Three</title></item>"
      "<item><link>https://l.example/4</link><title>Four</title><pubDate>2026-12-22T00:00:00Z</pubDate></item>"
      "<item><title>Five</title><pubDate>2026-12-21T00:00:00Z</pubDate></item>"
      "<item><guid>__proto__</guid><title>Proto</title><pubDate>2026-12-19T00:00:00Z</pubDate></item>"
      "<item><guid>g9</guid><title>Nine</title><pubDate>2026-12-24T00:00:00Z</pubDate></item>"
      "</channel></rss>",
      ""};
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  ASSERT_EQ(r.error, news::RunError::None);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::None);
  EXPECT_EQ(r.added, 1u);  // only g9: the rest are known, whoever fetched them
  news::FeedIndex index;
  ASSERT_EQ(news::loadIndex(c.fs, Str(kDir), "https://idx.example/rss", index), news::Load::Ok);
  EXPECT_TRUE(entryHas(index, "g9", "file"));
  // Every plugin entry is written back as it was.
  JsonDocument before;
  ASSERT_FALSE(deserializeJson(before, pluginIndex));
  for (JsonPairConst kv : before["items"].as<JsonObjectConst>()) {
    EXPECT_EQ(compact(index.items()[news::jsonView(kv.key())]), compact(kv.value())) << news::jsonView(kv.key());
  }
}

TEST(NewsStoreTest, FullTextUsesThePageAndCancelStops) {
  Card c(50, true);
  std::vector<Item> items = numbered(1, 1);
  c.serve(items);
  std::ifstream in(std::string(NEWS_FIXTURE_DIR) + "/article.html");
  std::stringstream page;
  page << in.rdbuf();
  c.net.responses["https://site.example/i1"] = {page.str(), "text/html; charset=utf-8"};
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.added, 1u);
  ASSERT_EQ(c.net.requested.size(), 2u);
  EXPECT_EQ(c.net.requested[1], "https://site.example/i1");
  const std::string& epub = c.fs.files["/News/Feed/2026-12-20 Title i1.epub"];
  EXPECT_EQ(epub.find("Some text."), std::string::npos);  // the page's text, not the summary

  Card d(50);
  d.serve(numbered(1, 3));
  d.host.cancel = true;
  run(d.fs, d.net, d.host, r);
  EXPECT_EQ(r.error, news::RunError::Cancelled);
  EXPECT_TRUE(d.fs.epubs(kDir).empty());

  Card e(50);
  e.net.online = false;
  run(e.fs, e.net, e.host, r);
  EXPECT_EQ(r.error, news::RunError::NoWifi);
  Card f(50);
  f.host.now = 0;
  run(f.fs, f.net, f.host, r);
  EXPECT_EQ(r.error, news::RunError::ClockUnset);
}

TEST(NewsStoreTest, LimitsEndFeedsWithAReason) {
  Card c(50);
  c.serve(numbered(1, 2));
  c.net.responses[kFeedUrl].body.append(news::kFeedCap, ' ');
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  ASSERT_EQ(r.feeds.size(), 1u);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::TooLarge);
  EXPECT_FALSE(c.fs.exists("/News/Feed/news-index.json"));

  Card d(50);
  d.serve(numbered(1, 2));
  d.host.elapsed = news::kRunLimitMs;
  run(d.fs, d.net, d.host, r);
  ASSERT_EQ(r.feeds.size(), 1u);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::TimeLimit);
  EXPECT_TRUE(d.net.requested.empty());
  EXPECT_FALSE(d.fs.exists("/plugins/news/refresh.lock"));

  Card e(50);
  e.net.responses[kFeedUrl].status = news::FetchStatus::Redirect;
  run(e.fs, e.net, e.host, r);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::Redirect);

  // A newer feeds.json is never refreshed or rewritten.
  Card f(50);
  f.fs.files["/plugins/news/feeds.json"] = R"({"format":2,"feeds":[]})";
  run(f.fs, f.net, f.host, r);
  EXPECT_EQ(r.error, news::RunError::FeedsNewer);
  EXPECT_EQ(f.fs.files["/plugins/news/feeds.json"], R"({"format":2,"feeds":[]})");
}

// --- review fixes --------------------------------------------------------------

TEST(NewsStoreTest, RoomSharedNamesAndNamingMatchThePlugin) {
  JsonDocument g = loadStoreGolden();
  for (JsonObjectConst c : g["room"].as<JsonArrayConst>()) {
    news::FeedIndex index;
    ASSERT_TRUE(index.reset("https://idx.example/rss"));
    for (int k = 0; k < c["n"].as<int>(); k++) {
      JsonObject e = index.items()["f" + std::to_string(k)].to<JsonObject>();
      e["file"] = "f" + std::to_string(k) + ".epub";
      e["date"] = "2026-01-01T00:00:00.000Z";
    }
    for (int k = 0; k < c["m"].as<int>(); k++) {
      char date[40];
      std::snprintf(date, sizeof(date), "2026-02-%02dT00:00:00.000Z", k + 1);
      JsonObject e = index.items()["r" + std::to_string(k)].to<JsonObject>();
      e["removed"] = true;
      e["date"] = date;
    }
    EXPECT_EQ(index.makeRoom(c["needed"].as<size_t>()), c["room"].as<size_t>());
    std::vector<std::string> left;
    const news::FeedIndex& ro = index;
    for (JsonPairConst kv : ro.items()) {
      if (news::jsTruthy(kv.value()["removed"])) left.emplace_back(news::jsonView(kv.key()));
    }
    ASSERT_EQ(left.size(), c["removedLeft"].size());
    for (size_t i = 0; i < left.size(); i++) EXPECT_EQ(left[i], sv(c["removedLeft"][i]));
  }
  for (JsonObjectConst c : g["shared"].as<JsonArrayConst>()) {
    news::FeedIndex index;
    ASSERT_TRUE(index.reset("https://idx.example/rss"));
    for (JsonPairConst kv : c["items"].as<JsonObjectConst>()) index.items()[news::jsonView(kv.key())] = kv.value();
    news::Vec<Str> removed;
    index.applyKeeping(c["keep"].as<uint16_t>(), removed);
    ASSERT_EQ(removed.size(), c["removed"].size());
    for (size_t i = 0; i < removed.size(); i++) EXPECT_EQ(view(removed[i]), sv(c["removed"][i]));
  }
  const JsonObjectConst n = g["naming"];
  news::FeedIndex index;
  ASSERT_TRUE(index.reset("https://idx.example/rss"));
  index.items()["old"]["file"] = n["indexFile"];
  news::Vec<Str> taken;
  taken.emplace_back("other.epub");
  index.takenNames(taken);
  int64_t now = 0;
  ASSERT_TRUE(news::parseDateMs("2026-12-24T12:00:00.000Z", now));
  EXPECT_EQ(view(news::articleFileName(sv(n["title"]), sv(n["date"]), taken, now)), sv(n["name"]));
}

TEST(NewsStoreTest, JsonIsReadOnlyWhenJsonParseWouldReadIt) {
  for (const char* bad : {"{'format':1}", "{format:1}", "{\"a\":\"x\ny\"}", "{\"format\":1} x", "{\"a\":\"\\ud800\"}",
                          "{\"a\":\"\\udc00\"}", "[1,]", "{\"a\":1,}", "01", "{\"a\":.5}", "{\"a\":\"\\x41\"}",
                          "{\"a\":\"\xff\"}", "NaN", "{\"a\":1}{}"}) {
    EXPECT_FALSE(news::strictJson(bad)) << bad;
  }
  for (const char* good :
       {"{}", "[]", "\xef\xbb\xbf{\"format\":1}", " {\"a\":[1,-0,2.5e-3,true,false,null]} ",
        "{\"a\":\"\\ud83d\\ude00\\u00e9\\n\"}", "\"x\"", "-1E+2", "{\"\xc3\xa9\":\"\xe2\x82\xac\"}"}) {
    EXPECT_TRUE(news::strictJson(good)) << good;
  }
  news::FeedsFile f;
  EXPECT_EQ(f.parse("{'format':1}"), news::Load::Bad);
  EXPECT_FALSE(f.writable());
  EXPECT_EQ(f.parse("\xef\xbb\xbf{\"format\":1,\"keep\":10}"), news::Load::Ok);
  EXPECT_TRUE(f.writable());
  EXPECT_EQ(f.keep, 10);
  EXPECT_FALSE(news::lockHeld("{'started':1798113300000,'token':'plugin'}", 1798113600000LL, "app"));
}

TEST(NewsStoreTest, FeedFileRecoversFromACutReplaceAndRefusesUnsafeSaves) {
  MemFs fs;
  fs.dirs.insert("/plugins/news");
  // A replace cut between its renames: the old file as .bak, the new as .part.
  fs.files["/plugins/news/feeds.json.bak"] =
      R"({"format":1,"feeds":[{"name":"A","url":"https://a.example/"},{"name":"B","url":"https://b.example/"}]})";
  fs.files["/plugins/news/feeds.json.part"] = R"({"format":1,"feeds":[{"name":"A","url":"https://a.example/"}]})";
  Str dir = news::findPluginDir(fs);
  news::FeedsFile feeds;
  ASSERT_EQ(news::loadFeeds(fs, dir, feeds), news::Load::Ok);
  EXPECT_EQ(feeds.feeds.size(), 2u);
  // A cut .bak is skipped for the .part.
  fs.files["/plugins/news/feeds.json.bak"] = R"({"format":1,"feeds":[)";
  ASSERT_EQ(news::loadFeeds(fs, dir, feeds), news::Load::Ok);
  EXPECT_EQ(feeds.feeds.size(), 1u);

  // A list that failed to load can't be saved.
  fs.files["/plugins/news/feeds.json"] = R"({"format":2,"feeds":[]})";
  EXPECT_EQ(news::loadFeeds(fs, dir, feeds), news::Load::Newer);
  EXPECT_FALSE(feeds.add("C", "https://c.example/") && news::saveFeeds(fs, dir, feeds));
  EXPECT_EQ(fs.files["/plugins/news/feeds.json"], R"({"format":2,"feeds":[]})");
  // A folder being installed is left alone.
  fs.files["/plugins/news/feeds.json"] = R"({"format":1,"feeds":[]})";
  fs.files["/plugins/news/.installing"] = "";
  EXPECT_EQ(news::loadFeeds(fs, dir, feeds), news::Load::Installing);
  news::FeedsFile fresh;
  ASSERT_TRUE(fresh.add("C", "https://c.example/"));
  EXPECT_FALSE(news::saveFeeds(fs, dir, fresh));
  EXPECT_EQ(fs.files["/plugins/news/feeds.json"], R"({"format":1,"feeds":[]})");

  // The index recovers the same way (the .part first, as the plugin writes it).
  fs.files["/News/Feed/news-index.json.bak"] = R"({"format":1,"items":{"old":{"file":"o.epub"}}})";
  news::FeedIndex index;
  loadIndex(fs, index);
  EXPECT_TRUE(index.has("old"));
}

TEST(NewsStoreTest, ArticlesAreWrittenUnderAPartNameAndStalePartsGo) {
  Card c(50);
  c.serve(numbered(1, 1));
  c.fs.files["/News/Feed/2026-12-19 Cut.epub.part"] = "half";
  c.fs.files["/News/Feed/news-index.json.part"] = "";  // not an article: kept (and empty: read as empty)
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.added, 1u);
  EXPECT_FALSE(c.fs.files.count("/News/Feed/2026-12-19 Cut.epub.part"));
  EXPECT_TRUE(c.fs.files.count("/News/Feed/2026-12-20 Title i1.epub"));
  for (const auto& f : c.fs.files) EXPECT_EQ(f.first.find(".epub.part"), std::string::npos) << f.first;
  // A failed move removes the part.
  Card d(50);
  d.serve(numbered(1, 1));
  d.fs.failReplaceContaining = ".epub";
  run(d.fs, d.net, d.host, r);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::Write);
  for (const auto& f : d.fs.files) EXPECT_EQ(f.first.find(".epub"), std::string::npos) << f.first;
}

TEST(NewsStoreTest, AFullIndexTakesNoMoreAndSaysSo) {
  Card c(0);  // keep all
  news::FeedIndex index;
  ASSERT_TRUE(index.reset(kFeedUrl));
  for (size_t k = 0; k < news::kMaxIndexEntries; k++) {
    JsonObject e = index.items()["k" + std::to_string(k)].to<JsonObject>();
    e["file"] = "k" + std::to_string(k) + ".epub";
    e["date"] = "2026-01-01T00:00:00.000Z";
  }
  c.fs.dirs.insert(kDir);
  ASSERT_TRUE(news::saveIndex(c.fs, Str(kDir), index));
  c.serve(numbered(1, 2));
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::IndexFull);
  EXPECT_EQ(r.added, 0u);
  EXPECT_TRUE(c.fs.epubs(kDir).empty());
}

TEST(NewsStoreTest, SleepRefreshIsDueOnlyWhenSetAndTheIntervalPassed) {
  constexpr int64_t hour = 3600000;
  const int64_t now = 1798113600000LL;                                    // 2026-12-24T12:00Z
  EXPECT_FALSE(news::sleepRefreshDue(0, 0, now));                         // Off
  EXPECT_FALSE(news::sleepRefreshDue(3, 0, news::kEarliestClockMs - 1));  // clock unset
  EXPECT_TRUE(news::sleepRefreshDue(3, 0, now));                          // never refreshed
  EXPECT_TRUE(news::sleepRefreshDue(3, now - 4 * hour, now));             // the spec's "Due at sleep"
  EXPECT_TRUE(news::sleepRefreshDue(3, now - 3 * hour, now));             // exactly
  EXPECT_FALSE(news::sleepRefreshDue(3, now - 3 * hour + 1, now));        // not yet
  EXPECT_FALSE(news::sleepRefreshDue(24, now - 23 * hour, now));
  EXPECT_TRUE(news::sleepRefreshDue(24, now - 24 * hour, now));
  EXPECT_TRUE(news::sleepRefreshDue(1, now + hour, now));  // dated in the future
}

// A try that failed (no network, locked, memory, the clock) waits an hour,
// not until the next sleep; one dated in the future doesn't hold it back.
TEST(NewsStoreTest, SleepRefreshWaitsAnHourAfterATry) {
  constexpr int64_t hour = 3600000;
  const int64_t now = 1798113600000LL;
  EXPECT_FALSE(news::sleepRefreshDue(3, 0, now, now - 10 * 60000));  // tried 10 minutes ago
  EXPECT_FALSE(news::sleepRefreshDue(1, 0, now, now - hour + 1));
  EXPECT_TRUE(news::sleepRefreshDue(1, 0, now, now - hour));                     // an hour later
  EXPECT_TRUE(news::sleepRefreshDue(24, 0, now, now - 2 * hour));                // the hour, not the interval
  EXPECT_FALSE(news::sleepRefreshDue(24, now - 3 * hour, now, now - 2 * hour));  // the interval still counts
  EXPECT_TRUE(news::sleepRefreshDue(3, 0, now, now + hour));                     // dated in the future
}

// Nothing to join Wi-Fi for: no feeds.json, an unreadable or newer one, or no feeds.
TEST(NewsStoreTest, SleepRefreshNeedsAFeed) {
  MemFs fs;
  fs.dirs.insert("/plugins/news");
  const Str dir = news::findPluginDir(fs);
  const std::string path = "/plugins/news/feeds.json";
  EXPECT_FALSE(news::hasFeedsToRefresh(fs, Str()));
  fs.files[path] = R"({"format":1,"feeds":[]})";
  EXPECT_FALSE(news::hasFeedsToRefresh(fs, dir));
  fs.files[path] = R"({"format":1,"feeds":[)";
  EXPECT_FALSE(news::hasFeedsToRefresh(fs, dir));
  fs.files[path] = R"({"format":2,"feeds":[{"url":"https://example.com/feed"}]})";
  EXPECT_FALSE(news::hasFeedsToRefresh(fs, dir));
  fs.files[path] = R"({"format":1,"feeds":[{"name":"A","url":"https://example.com/feed","folder":"A"}]})";
  EXPECT_TRUE(news::hasFeedsToRefresh(fs, dir));
}

// A run at sleep counts as a refresh only when a feed ended other than
// Cancelled or TimeLimit (a failed fetch counts: the feed was reached).
TEST(NewsStoreTest, SleepRunCountsOnlyWhenAFeedFinished) {
  news::RunResult run;
  EXPECT_FALSE(news::sleepRunReachedFeeds(run));
  run.feeds.resize(2);
  run.feeds[0].error = news::FeedError::TimeLimit;
  run.feeds[1].error = news::FeedError::Cancelled;
  EXPECT_FALSE(news::sleepRunReachedFeeds(run));
  run.feeds[1].error = news::FeedError::Fetch;
  EXPECT_TRUE(news::sleepRunReachedFeeds(run));
  run.feeds[1].error = news::FeedError::None;
  EXPECT_TRUE(news::sleepRunReachedFeeds(run));
}

TEST(NewsStoreTest, AppStateKeepsUnknownFieldsAndRefusesUnsafeSaves) {
  MemFs fs;
  fs.dirs.insert("/plugins/news");
  const Str dir = news::findPluginDir(fs);
  const std::string path = "/plugins/news/app.json";

  // None yet: Off, never refreshed; written as JSON.stringify(state, null, 2).
  news::AppState state;
  ASSERT_EQ(news::loadAppState(fs, dir, state), news::Load::Ok);
  EXPECT_EQ(state.sleepHours, 0);
  EXPECT_EQ(state.lastRefreshMs, 0);
  state.sleepHours = 3;
  state.lastRefreshMs = 1798113600123LL;
  ASSERT_TRUE(news::saveAppState(fs, dir, state));
  state.lastAttemptMs = 1798113600456LL;
  ASSERT_TRUE(news::saveAppState(fs, dir, state));
  EXPECT_EQ(fs.files[path],
            "{\n  \"format\": 1,\n  \"sleepRefreshHours\": 3,\n  \"lastRefresh\": 1798113600123,\n"
            "  \"lastAttempt\": 1798113600456\n}\n");
  news::AppState read;
  ASSERT_EQ(news::loadAppState(fs, dir, read), news::Load::Ok);
  EXPECT_EQ(read.sleepHours, 3);
  EXPECT_EQ(read.lastRefreshMs, 1798113600123LL);
  EXPECT_EQ(read.lastAttemptMs, 1798113600456LL);

  // Unknown fields stay where they were; only the listed intervals count.
  fs.files[path] = R"({"lastRefresh":5,"x":[1],"format":1,"sleepRefreshHours":6})";
  ASSERT_EQ(news::loadAppState(fs, dir, state), news::Load::Ok);
  EXPECT_EQ(state.sleepHours, 6);
  EXPECT_EQ(state.lastRefreshMs, 5);
  state.sleepHours = 12;
  ASSERT_TRUE(news::saveAppState(fs, dir, state));
  EXPECT_EQ(fs.files[path],
            "{\n  \"lastRefresh\": 5,\n  \"x\": [\n    1\n  ],\n  \"format\": 1,\n  \"sleepRefreshHours\": 12,\n"
            "  \"lastAttempt\": 0\n}\n");
  fs.files[path] = R"({"format":1,"sleepRefreshHours":5,"lastRefresh":-3})";
  ASSERT_EQ(news::loadAppState(fs, dir, state), news::Load::Ok);
  EXPECT_EQ(state.sleepHours, 0);
  EXPECT_EQ(state.lastRefreshMs, 0);

  // A damaged file gives the defaults and may be written over: only the app uses it.
  fs.files[path] = "{\"format\":1,";
  EXPECT_EQ(news::loadAppState(fs, dir, state), news::Load::Bad);
  EXPECT_EQ(state.sleepHours, 0);
  state.sleepHours = 1;
  EXPECT_TRUE(news::saveAppState(fs, dir, state));
  // A newer one is never written.
  fs.files[path] = R"({"format":2,"sleepRefreshHours":3})";
  EXPECT_EQ(news::loadAppState(fs, dir, state), news::Load::Newer);
  EXPECT_EQ(state.sleepHours, 0);
  EXPECT_FALSE(news::saveAppState(fs, dir, state));
  EXPECT_EQ(fs.files[path], R"({"format":2,"sleepRefreshHours":3})");
  // A cut replace is recovered from the .bak.
  fs.files.erase(path);
  fs.files[path + ".bak"] = R"({"format":1,"sleepRefreshHours":24})";
  ASSERT_EQ(news::loadAppState(fs, dir, state), news::Load::Ok);
  EXPECT_EQ(state.sleepHours, 24);
  // No plugin folder, or one being installed: nothing written.
  EXPECT_FALSE(news::saveAppState(fs, Str(), state));
  fs.files["/plugins/news/.installing"] = "";
  EXPECT_EQ(news::loadAppState(fs, dir, state), news::Load::Installing);
  EXPECT_FALSE(news::saveAppState(fs, dir, state));
  EXPECT_EQ(fs.files.count(path), 0u);
}

// --- the status page (README.md) ----------------------------------------------------

TEST(NewsStoreTest, StatusPageMatchesThePlugin) {
  const JsonDocument golden = loadStoreGolden();
  size_t n = 0;
  for (JsonObjectConst c : golden["readme"].as<JsonArrayConst>()) {
    news::FeedsFile feeds;
    ASSERT_EQ(feeds.parse(sv(c["feeds"])), news::Load::Ok) << n;
    Str out;
    ASSERT_TRUE(news::statusReadme(feeds, c["lastRun"], c["latest"], out)) << n;
    if (c["summary"].is<JsonObjectConst>()) {
      const JsonObjectConst want = c["summary"];
      EXPECT_EQ(out.size(), want["bytes"].as<size_t>()) << n;
      EXPECT_EQ(news::crc32(view(out)), want["crc32"].as<uint32_t>()) << n;
      const std::string_view tail = sv(want["tail"]);
      ASSERT_GE(out.size(), tail.size()) << n;
      EXPECT_EQ(view(out).substr(out.size() - tail.size()), tail) << n;
    } else {
      EXPECT_EQ(str(out), sv(c["out"])) << n;
    }
    n++;
  }
  EXPECT_EQ(n, 6u);
}

TEST(NewsStoreTest, StatusPageKeepsTheLastRunAndDropsRemovedFeeds) {
  MemFs fs;
  fs.dirs.insert("/plugins/news");
  const Str dir("/plugins/news");
  fs.files["/plugins/news/status.json"] =
      "{\"latest\":{\"https://a.example/\":[\"A1\"],\"https://gone.example/\":[\"G\"]},\"lastRun\":\"Monday\",\"x\":1}";
  news::FeedsFile feeds;
  ASSERT_EQ(feeds.parse("{\"format\":1,\"keep\":50,\"feeds\":[{\"name\":\"A\",\"url\":\"https://a.example/\","
                        "\"folder\":\"A\"},{\"name\":\"B\",\"url\":\"https://b.example/\",\"folder\":\"B\"}]}"),
            news::Load::Ok);
  // A feed edit: no new time or titles.
  ASSERT_TRUE(news::saveStatusPage(fs, dir, feeds, nullptr, {}));
  EXPECT_EQ(fs.files["/plugins/news/status.json"],
            "{\"lastRun\":\"Monday\",\"latest\":{\"https://a.example/\":[\"A1\"]},\"x\":1}");
  const std::string& readme = fs.files["/plugins/news/README.md"];
  EXPECT_NE(readme.find("Last refresh: Monday\n\n## A\n- A1\n\n## B\n(no articles yet)\n"), std::string::npos)
      << readme;

  // A refresh: its time, and B's titles replace none.
  news::Vec<news::FeedTitles> fresh;
  fresh.push_back({Str("https://b.example/"), {}});
  fresh.back().titles.emplace_back("B2");
  fresh.back().titles.emplace_back("B1");
  const Str when = news::lastRunText(1798113600000LL + 3600000);  // 13:00 in UTC+1
  EXPECT_EQ(str(when), "2026-12-24 13:00");
  ASSERT_TRUE(news::saveStatusPage(fs, dir, feeds, &when, fresh));
  EXPECT_EQ(fs.files["/plugins/news/status.json"],
            "{\"lastRun\":\"2026-12-24 13:00\",\"latest\":{\"https://a.example/\":[\"A1\"],"
            "\"https://b.example/\":[\"B2\",\"B1\"]},\"x\":1}");

  // An unreadable status.json gives the defaults, as plugin.js reads it.
  fs.files["/plugins/news/status.json"] = "{not json";
  ASSERT_TRUE(news::saveStatusPage(fs, dir, feeds, nullptr, {}));
  EXPECT_EQ(fs.files["/plugins/news/status.json"], "{\"lastRun\":\"\",\"latest\":{}}");

  // A folder being installed is left alone.
  fs.files["/plugins/news/.installing"] = "";
  fs.files.erase("/plugins/news/README.md");
  EXPECT_FALSE(news::saveStatusPage(fs, dir, feeds, nullptr, {}));
  EXPECT_EQ(fs.files.count("/plugins/news/README.md"), 0u);
}

TEST(NewsStoreTest, RefreshWritesTheStatusPage) {
  Card c(50);
  c.host.offset = -5 * 3600000LL;  // UTC-5: 07:00
  c.serve(numbered(1, 12));
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  ASSERT_EQ(r.error, news::RunError::None);
  const std::string& status = c.fs.files["/plugins/news/status.json"];
  EXPECT_EQ(
      status.rfind("{\"lastRun\":\"2026-12-24 07:00\",\"latest\":{\"https://feed.example/rss\":[\"Title i12\",", 0), 0u)
      << status;
  const std::string& readme = c.fs.files["/plugins/news/README.md"];
  EXPECT_NE(readme.find("Last refresh: 2026-12-24 07:00\n\n## Feed\n- Title i12\n"), std::string::npos) << readme;
  EXPECT_NE(readme.find("- Title i3\n"), std::string::npos);  // ten titles
  EXPECT_EQ(readme.find("- Title i2\n"), std::string::npos);

  // A feed that fails keeps its earlier titles.
  c.net.responses.clear();
  c.host.now += 3600000;
  run(c.fs, c.net, c.host, r);
  EXPECT_NE(c.fs.files["/plugins/news/README.md"].find("Last refresh: 2026-12-24 08:00\n\n## Feed\n- Title i12\n"),
            std::string::npos);
}

TEST(NewsStoreTest, KeepingSparesTheArticleTheReaderReopens) {
  Card c(10);  // a Keep choice
  c.serve(numbered(1, 10));
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  ASSERT_EQ(c.fs.epubs(kDir).size(), 10u);
  // The oldest is open in the reader (any case, as FAT compares names).
  c.host.spared = "/news/FEED/2026-12-20 title I1.epub";
  c.serve(numbered(1, 12));
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.added, 2u);
  EXPECT_EQ(r.feeds[0].removed, 1u);  // i2 goes; i1 stays this time
  EXPECT_TRUE(c.fs.files.count("/News/Feed/2026-12-20 Title i1.epub"));
  EXPECT_FALSE(c.fs.files.count("/News/Feed/2026-12-20 Title i2.epub"));
  news::FeedIndex index;
  loadIndex(c.fs, index);
  EXPECT_TRUE(entryHas(index, "i1", "file"));
  EXPECT_FALSE(entryHas(index, "i1", "kept"));  // not marked: only spared

  // Closed again: the next refresh keeps the newest ten as usual.
  c.host.spared.clear();
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.feeds[0].removed, 1u);
  EXPECT_FALSE(c.fs.files.count("/News/Feed/2026-12-20 Title i1.epub"));

  // A path in another folder spares nothing.
  c.host.spared = "/News/Other/2026-12-20 Title i3.epub";
  c.serve(numbered(1, 13));
  run(c.fs, c.net, c.host, r);
  EXPECT_FALSE(c.fs.files.count("/News/Feed/2026-12-20 Title i3.epub"));
}

TEST(NewsStoreTest, SparingNeedsAFileDirectlyInTheFeedsFolder) {
  for (const char* spared : {"/News/Feed/", "/News/Feed/sub/2026-12-20 Title i1.epub", "/News/Feed"}) {
    Card c(10);
    c.serve(numbered(1, 10));
    news::RunResult r;
    run(c.fs, c.net, c.host, r);
    c.host.spared = spared;
    c.serve(numbered(1, 11));
    run(c.fs, c.net, c.host, r);
    EXPECT_EQ(r.feeds[0].removed, 1u) << spared;
    EXPECT_FALSE(c.fs.files.count("/News/Feed/2026-12-20 Title i1.epub")) << spared;
  }
}

TEST(NewsStoreTest, StoppedRunsKeepTheLastRunAndTitles) {
  Card c(50);
  c.serve(numbered(1, 3));
  news::RunResult r;
  run(c.fs, c.net, c.host, r);
  ASSERT_TRUE(r.feeds[0].hasLatest);
  const std::string before = c.fs.files["/plugins/news/status.json"];
  ASSERT_NE(before.find("\"lastRun\":\"2026-12-24 12:00\""), std::string::npos) << before;

  // Cancelled before the feed: no titles, and the time stays.
  c.host.now += 3600000;
  c.host.cancel = true;
  run(c.fs, c.net, c.host, r);
  ASSERT_EQ(r.feeds.size(), 1u);
  EXPECT_EQ(r.feeds[0].error, news::FeedError::Cancelled);
  EXPECT_FALSE(r.feeds[0].hasLatest);
  EXPECT_EQ(c.fs.files["/plugins/news/status.json"], before);

  // Cancelled after the feed was read, nothing new: titles and time update.
  c.host.cancel = false;
  c.host.cancelAtStatus = true;
  run(c.fs, c.net, c.host, r);
  EXPECT_EQ(r.added, 0u);
  EXPECT_TRUE(r.feeds[0].hasLatest);
  EXPECT_NE(c.fs.files["/plugins/news/status.json"].find("\"lastRun\":\"2026-12-24 13:00\""), std::string::npos)
      << c.fs.files["/plugins/news/status.json"];
  c.host.cancelAtStatus = false;

  // Out of time before the feed is read: no titles either.
  c.host.cancel = false;
  news::FeedsFile feeds;
  ASSERT_EQ(feeds.parse(feedsJson(50)), news::Load::Ok);
  news::Buffers buffers;
  const std::string body = rss(numbered(1, 4));
  c.host.elapsed = 10;
  const news::FeedResult late =
      news::processFeed(feeds.feeds[0], 50, body, "application/rss+xml", c.fs, c.net, c.host, buffers, 5);
  EXPECT_EQ(late.error, news::FeedError::TimeLimit);
  EXPECT_FALSE(late.hasLatest);
}

TEST(NewsStoreTest, ZoneOffsetComesFromOneInstant) {
  constexpr int64_t noon = 1798113600000LL;  // 2026-12-24T12:00:00.000Z
  EXPECT_EQ(news::zoneOffsetMs(noon, 20261224, 13 * 3600), 3600000);
  EXPECT_EQ(news::zoneOffsetMs(noon + 999, 20261224, 13 * 3600), 3600000);
  EXPECT_EQ(news::zoneOffsetMs(noon, 20261224, 7 * 3600), -5 * 3600000LL);
  EXPECT_EQ(news::zoneOffsetMs(noon, 20261225, 1800), 12 * 3600000LL + 1800000);  // UTC+12:30
  EXPECT_EQ(news::zoneOffsetMs(noon, 20261224, 1 * 3600 + 30 * 60), -(10 * 3600000LL + 1800000));
  EXPECT_EQ(news::zoneOffsetMs(news::kEarliestClockMs, 20250101, 5 * 3600 + 1800), 5 * 3600000LL + 1800000);
  EXPECT_EQ(news::zoneOffsetMs(noon, 20240229, 12 * 3600), -(1029LL * 86400000));  // a leap day
}

TEST(NewsStoreTest, OnlyOurOwnLockIsRemovedForAStoppedRefresh) {
  MemFs fs;
  fs.dirs.insert("/plugins/news");
  const Str dir("/plugins/news");
  const std::string path = "/plugins/news/refresh.lock";
  EXPECT_FALSE(news::releaseOwnLock(fs, dir, "app1"));  // none
  fs.files[path] = std::string(news::lockText(1798113600000LL, "plugin9").c_str());
  EXPECT_FALSE(news::releaseOwnLock(fs, dir, "app1"));
  EXPECT_TRUE(fs.files.count(path));
  fs.files[path] = std::string(news::lockText(1798113600000LL, "app1").c_str());
  EXPECT_FALSE(news::releaseOwnLock(fs, dir, ""));
  EXPECT_TRUE(news::releaseOwnLock(fs, dir, "app1"));
  EXPECT_FALSE(fs.files.count(path));
  fs.files[path] = "not json";
  EXPECT_FALSE(news::releaseOwnLock(fs, dir, "app1"));
}
