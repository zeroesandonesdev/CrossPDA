// lib/News against plugins/news/news-core.js: every golden in test/news/golden
// (written by test/news_plugin/make-goldens.js) must come out the same.
#include <ArduinoJson.h>
#include <NewsArticle.h>
#include <NewsEpub.h>
#include <NewsFeed.h>
#include <NewsMarkup.h>
#include <NewsText.h>
#include <PimMemory.h>
#include <gtest/gtest.h>

#include <chrono>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

using news::Str;

namespace pim {
extern size_t hostPsramLimit;
extern size_t hostPsramInUse;
}  // namespace pim

namespace {

JsonDocument loadGolden(const char* name) {
  std::ifstream in(std::string(NEWS_GOLDEN_DIR) + "/" + name);
  std::stringstream text;
  text << in.rdbuf();
  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, text.str());
  EXPECT_FALSE(err) << name << ": " << err.c_str();
  return doc;
}

std::string readFixture(const char* name) {
  std::ifstream in(std::string(NEWS_FIXTURE_DIR) + "/" + name, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

std::string_view sv(JsonVariantConst v) {
  const JsonString s = v.as<JsonString>();
  return std::string_view(s.c_str(), s.size());
}
std::string str(const Str& s) { return std::string(s.data(), s.size()); }
std::string str(JsonVariantConst v) { return std::string(sv(v)); }

std::string fromHex(std::string_view hex) {
  std::string out;
  for (size_t i = 0; i + 1 < hex.size(); i += 2)
    out.push_back(static_cast<char>(std::stoi(std::string(hex.substr(i, 2)), nullptr, 16)));
  return out;
}

int64_t goldenNow() {
  static int64_t now = [] {
    JsonDocument doc = loadGolden("epub.json");
    int64_t ms = 0;
    EXPECT_TRUE(news::parseDateMs(sv(doc["now"]), ms));
    return ms;
  }();
  return now;
}

// Runs `check` on each [input, expected...] row, counting the rows.
size_t eachRow(JsonArrayConst rows, const std::function<void(JsonArrayConst)>& check) {
  size_t n = 0;
  for (JsonArrayConst row : rows) {
    check(row);
    n++;
  }
  return n;
}

double millisSince(std::chrono::steady_clock::time_point start) {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

std::string repeat(std::string_view s, size_t n) {
  std::string out;
  out.reserve(s.size() * n);
  for (size_t k = 0; k < n; k++) out.append(s);
  return out;
}

// make-goldens.js build(): [text, count] runs joined.
std::string build(JsonArrayConst runs) {
  std::string out;
  for (JsonArrayConst r : runs) out += repeat(sv(r[0]), r[1].as<size_t>());
  return out;
}

// make-goldens.js summary(): a big output by its length, CRC-32 and ends.
void expectSummary(const Str& got, JsonObjectConst want, const std::string& what) {
  const std::string_view g(got.data(), got.size());
  EXPECT_EQ(g.size(), want["bytes"].as<size_t>()) << what;
  EXPECT_EQ(news::crc32(g), want["crc32"].as<uint32_t>()) << what;
  const std::string_view head = sv(want["head"]);
  const std::string_view tail = sv(want["tail"]);
  EXPECT_EQ(g.substr(0, head.size()), head) << what;
  if (g.size() >= tail.size()) {
    EXPECT_EQ(g.substr(g.size() - tail.size()), tail) << what;
  }
}

Str serialized(const news::Markup& m, size_t cap = news::kOutputCap) {
  Str out;
  EXPECT_EQ(m.serializeChildren(m.root(), cap, out), news::Result::Ok);
  return out;
}

Str sanitized(std::string_view html) {
  Str out;
  EXPECT_TRUE(news::sanitizeHtml(html, out));
  return out;
}

Str body(const news::FeedItem& it) {
  Str out;
  EXPECT_TRUE(news::itemBody(it, out));
  return out;
}

Str decoded(std::string_view bytes, std::string_view contentType) {
  Str out;
  EXPECT_TRUE(news::decodeBytes(bytes, contentType, out));
  return out;
}

// Gives "PSRAM" a size for one test; the host allocator then fails
// psramTryAlloc and aborts psramAlloc past it, as the device does.
class PsramLimit {
 public:
  explicit PsramLimit(size_t bytes) { pim::hostPsramLimit = pim::hostPsramInUse + bytes; }
  ~PsramLimit() { pim::hostPsramLimit = SIZE_MAX; }
};

}  // namespace

TEST(NewsTest, TextRulesMatchThePlugin) {
  JsonDocument doc = loadGolden("text.json");
  EXPECT_GT(
      eachRow(doc["clean"], [](JsonArrayConst r) { EXPECT_EQ(str(news::clean(sv(r[0]))), str(r[1])) << str(r[0]); }),
      30u);
  eachRow(doc["fold"], [](JsonArrayConst r) { EXPECT_EQ(str(news::fold(sv(r[0]))), str(r[1])) << str(r[0]); });
  eachRow(doc["escapeXml"],
          [](JsonArrayConst r) { EXPECT_EQ(str(news::escapeXml(sv(r[0]))), str(r[1])) << str(r[0]); });
  eachRow(doc["decodeEntities"],
          [](JsonArrayConst r) { EXPECT_EQ(str(news::decodeEntities(sv(r[0]))), str(r[1])) << str(r[0]); });
  eachRow(doc["safeName"], [](JsonArrayConst r) {
    EXPECT_EQ(str(news::safeName(sv(r[0]))), str(r[1])) << str(r[0]);
    EXPECT_EQ(str(news::safeName(sv(r[0]), 64)), str(r[2])) << str(r[0]);
  });
  eachRow(doc["utf8Cut"], [](JsonArrayConst r) {
    EXPECT_EQ(str(news::utf8Cut(sv(r[0]), 5)), str(r[1])) << str(r[0]);
    EXPECT_EQ(str(news::utf8Cut(sv(r[0]), 64)), str(r[2])) << str(r[0]);
  });
  eachRow(doc["hasText"], [](JsonArrayConst r) { EXPECT_EQ(news::hasText(sv(r[0])), r[1].as<bool>()) << str(r[0]); });
}

TEST(NewsTest, MarkupParsesAsThePluginDoes) {
  JsonDocument doc = loadGolden("markup.json");
  for (const char* mode : {"html", "xml"}) {
    const bool html = std::string(mode) == "html";
    eachRow(doc[mode], [html, mode](JsonArrayConst r) {
      news::Markup m;
      ASSERT_EQ(m.parse(sv(r[0]), html), news::Result::Ok);
      EXPECT_EQ(str(serialized(m)), str(r[1])) << mode << ": " << str(r[0]);
    });
  }
  size_t n = 0;
  for (JsonObjectConst c : doc["limits"].as<JsonArrayConst>()) {
    const std::string src = build(c["runs"]);
    news::Markup m;
    ASSERT_EQ(m.parse(src, c["html"].as<bool>()), news::Result::Ok);
    EXPECT_EQ(m.truncated(), c["truncated"].as<bool>()) << n;
    EXPECT_LE(m.size(), news::Markup::kMaxNodes);
    expectSummary(serialized(m, c["cap"].as<size_t>()), c["out"], "limit " + std::to_string(n));
    n++;
  }
  EXPECT_GE(n, 8u);
}

TEST(NewsTest, DatesMatchJavaScript) {
  JsonDocument doc = loadGolden("dates.json");
  EXPECT_GT(eachRow(doc["isoDate"],
                    [](JsonArrayConst r) { EXPECT_EQ(str(news::isoDate(sv(r[0]))), str(r[1])) << str(r[0]); }),
            50u);
  eachRow(doc["dateDay"],
          [](JsonArrayConst r) { EXPECT_EQ(str(news::dateDay(sv(r[0]), goldenNow())), str(r[1])) << str(r[0]); });
}

TEST(NewsTest, LinksResolveAsTheUrlParserDoes) {
  JsonDocument doc = loadGolden("urls.json");
  EXPECT_GT(eachRow(doc["resolveUrl"],
                    [](JsonArrayConst r) {
                      EXPECT_EQ(str(news::resolveUrl(sv(r[0]), sv(r[1]))), str(r[2]))
                          << "'" << str(r[0]) << "' against '" << str(r[1]) << "'";
                    }),
            100u);
}

TEST(NewsTest, CharsetsDecodeAsThePluginDoes) {
  JsonDocument doc = loadGolden("charsets.json");
  for (JsonObjectConst c : doc["cases"].as<JsonArrayConst>()) {
    const std::string bytes = fromHex(sv(c["bytes"]));
    const std::string_view view(bytes);
    EXPECT_EQ(str(news::declaredCharset(view.substr(0, 2048), sv(c["contentType"]))), str(c["declared"]))
        << str(c["bytes"]);
    EXPECT_EQ(str(decoded(view, sv(c["contentType"]))), str(c["text"])) << str(c["bytes"]);
  }
}

namespace {

// One feeds.json case; big ones keep only summaries of their HTML.
void checkFeed(std::string_view xml, JsonObjectConst c, bool summaries) {
  SCOPED_TRACE(str(c["name"]));
  news::Feed feed;
  const news::Result r = news::parseFeed(xml, sv(c["base"]), feed);
  if (c["error"].as<bool>()) {
    EXPECT_EQ(r, news::Result::Invalid);
    return;
  }
  ASSERT_EQ(r, news::Result::Ok);
  const char* types[] = {"", "rss", "rdf", "atom"};
  EXPECT_EQ(types[static_cast<int>(feed.type)], str(c["type"]));
  EXPECT_EQ(str(feed.title), str(c["title"]));
  EXPECT_EQ(str(feed.language), str(c["language"]));
  JsonArrayConst items = c["items"];
  ASSERT_EQ(feed.items.size(), items.size());
  for (size_t k = 0; k < items.size(); k++) {
    const news::FeedItem& it = feed.items[k];
    JsonObjectConst want = items[k];
    EXPECT_EQ(str(it.guid), str(want["guid"])) << k;
    EXPECT_EQ(str(it.link), str(want["link"])) << k;
    EXPECT_EQ(str(it.title), str(want["title"])) << k;
    EXPECT_EQ(str(it.author), str(want["author"])) << k;
    EXPECT_EQ(str(it.date), str(want["date"])) << k;
    EXPECT_EQ(str(news::itemKey(it)), str(want["key"])) << k;
    EXPECT_EQ(news::summaryOnly(it), want["summaryOnly"].as<bool>()) << k;
    if (summaries) {
      expectSummary(it.summaryHtml, want["summaryHtml"], "summary " + std::to_string(k));
      expectSummary(it.contentHtml, want["contentHtml"], "content " + std::to_string(k));
      expectSummary(body(it), want["body"], "body " + std::to_string(k));
    } else {
      EXPECT_EQ(str(it.summaryHtml), str(want["summaryHtml"])) << k;
      EXPECT_EQ(str(it.contentHtml), str(want["contentHtml"])) << k;
      EXPECT_EQ(str(body(it)), str(want["body"])) << k;
    }
  }
}

}  // namespace

TEST(NewsTest, FeedsParseAsThePluginDoes) {
  JsonDocument doc = loadGolden("feeds.json");
  for (JsonObjectConst c : doc["cases"].as<JsonArrayConst>()) checkFeed(sv(c["xml"]), c, false);
}

TEST(NewsTest, FeedLimitsMatchThePlugin) {
  JsonDocument doc = loadGolden("feeds.json");
  size_t n = 0;
  for (JsonObjectConst c : doc["limits"].as<JsonArrayConst>()) {
    checkFeed(build(c["runs"]), c, true);
    n++;
  }
  EXPECT_GE(n, 8u);
}

TEST(NewsTest, ArticlesSanitiseAndExtractAsThePluginDoes) {
  JsonDocument doc = loadGolden("articles.json");
  eachRow(doc["sanitize"], [](JsonArrayConst r) { EXPECT_EQ(str(sanitized(sv(r[0]))), str(r[1])) << str(r[0]); });
  size_t n = 0;
  for (JsonObjectConst c : doc["sanitizeLimits"].as<JsonArrayConst>()) {
    expectSummary(sanitized(build(c["runs"])), c["out"], "sanitize limit " + std::to_string(n));
    n++;
  }
  EXPECT_GE(n, 7u);
  for (JsonObjectConst c : doc["extract"].as<JsonArrayConst>()) {
    SCOPED_TRACE(str(c["name"]));
    news::ExtractedArticle got;
    const news::Result r = news::extractArticle(sv(c["html"]), got);
    if (c["result"].isNull()) {
      EXPECT_EQ(r, news::Result::Invalid);
      continue;
    }
    ASSERT_EQ(r, news::Result::Ok);
    EXPECT_EQ(str(got.title), str(c["result"]["title"]));
    EXPECT_EQ(str(got.html), str(c["result"]["html"]));
  }
}

TEST(NewsTest, FileNamesMatchThePlugin) {
  JsonDocument doc = loadGolden("epub.json");
  for (JsonObjectConst c : doc["names"].as<JsonArrayConst>()) {
    news::Vec<Str> taken;
    for (JsonVariantConst t : c["taken"].as<JsonArrayConst>()) taken.emplace_back(sv(t).data(), sv(t).size());
    EXPECT_EQ(str(news::articleFileName(sv(c["title"]), sv(c["date"]), taken, goldenNow())), str(c["name"]))
        << str(c["title"]);
  }
}

TEST(NewsTest, EpubFilesMatchThePlugin) {
  JsonDocument doc = loadGolden("epub.json");
  for (JsonObjectConst c : doc["articles"].as<JsonArrayConst>()) {
    JsonObjectConst a = c["article"];
    SCOPED_TRACE(str(a["key"]));
    news::Article article;
    article.key = Str(sv(a["key"]));
    article.title = Str(sv(a["title"]));
    article.feedName = Str(sv(a["feedName"]));
    article.author = Str(sv(a["author"]));
    article.date = Str(sv(a["date"]));
    article.link = Str(sv(a["link"]));
    article.language = Str(sv(a["language"]));
    article.bodyXhtml = Str(sv(a["bodyXhtml"]));
    article.fallbackText = Str(sv(a["fallbackText"]));
    news::EpubFile files[news::kEpubFileCount];
    ASSERT_TRUE(news::buildEpubFiles(article, goldenNow(), files));
    JsonArrayConst want = c["files"];
    ASSERT_EQ(want.size(), news::kEpubFileCount);
    for (size_t k = 0; k < news::kEpubFileCount; k++) {
      EXPECT_EQ(std::string(files[k].path), str(want[k][0]));
      EXPECT_EQ(str(files[k].data), str(want[k][1])) << files[k].path;
    }
  }
}

namespace {

class MemorySink : public news::ZipSink {
 public:
  bool write(const uint8_t* data, size_t size) override {
    if (failAfter >= 0 && static_cast<int64_t>(bytes.size() + size) > failAfter) return false;
    bytes.append(reinterpret_cast<const char*>(data), size);
    return true;
  }
  std::string bytes;
  int64_t failAfter = -1;
};

uint32_t le32(const std::string& b, size_t at) {
  return static_cast<uint8_t>(b[at]) | static_cast<uint8_t>(b[at + 1]) << 8 | static_cast<uint8_t>(b[at + 2]) << 16 |
         static_cast<uint32_t>(static_cast<uint8_t>(b[at + 3])) << 24;
}

}  // namespace

TEST(NewsTest, ZipWriterStoresEntries) {
  EXPECT_EQ(news::crc32("123456789"), 0xcbf43926u);
  EXPECT_EQ(news::crc32(""), 0u);
  MemorySink sink;
  news::ZipWriter zip(sink);
  ASSERT_TRUE(zip.add("mimetype", "application/epub+zip"));
  ASSERT_TRUE(zip.add("a/b.txt", "hello"));
  ASSERT_TRUE(zip.finish());
  const std::string& b = sink.bytes;
  EXPECT_EQ(le32(b, 0), 0x04034b50u);
  EXPECT_EQ(b.substr(30, 8), "mimetype");  // first, at the fixed offset readers look for
  EXPECT_EQ(b.substr(38, 20), "application/epub+zip");
  // End of central directory: 2 entries, directory just before it.
  const size_t end = b.size() - 22;
  EXPECT_EQ(le32(b, end), 0x06054b50u);
  EXPECT_EQ(static_cast<uint8_t>(b[end + 10]), 2);
  const uint32_t dirSize = le32(b, end + 12);
  const uint32_t dirStart = le32(b, end + 16);
  EXPECT_EQ(dirStart + dirSize, end);
  EXPECT_EQ(le32(b, dirStart), 0x02014b50u);

  // 65,535 entries is the most a zip without Zip64 can list.
  MemorySink many;
  news::ZipWriter full(many);
  for (size_t k = 0; k < 0xffff; k++) ASSERT_TRUE(full.add("e", ""));
  EXPECT_FALSE(full.add("e", ""));
  EXPECT_FALSE(full.finish());

  MemorySink failing;
  failing.failAfter = 40;
  news::ZipWriter broken(failing);
  EXPECT_FALSE(broken.add("mimetype", "application/epub+zip"));
  EXPECT_FALSE(broken.add("x", "y"));
  EXPECT_FALSE(broken.finish());
}

// --- hostile input: each must finish quickly, as in news-core.test.js -------
TEST(NewsTest, HostileStylesAreQuick) {
  const std::string html = repeat("<style></style>", 512 * 1024 / 15);
  const auto start = std::chrono::steady_clock::now();
  sanitized(html);
  EXPECT_LT(millisSince(start), 2000);
}

TEST(NewsTest, HostileUnclosedTagsAreQuickAndBounded) {
  const std::string html = repeat("<a>", 85000) + repeat("</b>", 85000);
  const auto start = std::chrono::steady_clock::now();
  news::Markup m;
  ASSERT_EQ(m.parse(html, true), news::Result::Ok);
  EXPECT_LT(millisSince(start), 2000);
  EXPECT_TRUE(m.truncated());  // 85,000 elements: past the budget
  EXPECT_LE(m.size(), news::Markup::kMaxNodes);
}

TEST(NewsTest, HostileLessThanSignsAreQuick) {
  news::FeedItem item;
  item.contentHtml = Str(repeat("<", 200000) + "x");
  const auto start = std::chrono::steady_clock::now();
  EXPECT_FALSE(news::summaryOnly(item));
  EXPECT_LT(millisSince(start), 2000);
  item.contentHtml = Str(repeat("<", 10) + "x");
  EXPECT_FALSE(news::summaryOnly(item));
}

TEST(NewsTest, DeepNestingIsFlattenedNotAStackOverflow) {
  const std::string html = repeat("<div>", 100000) + "<p>" + repeat("word ", 60) + "</p>" + repeat("</div>", 100000);
  const auto start = std::chrono::steady_clock::now();
  EXPECT_NE(sanitized(html).find("word"), Str::npos);
  news::ExtractedArticle article;
  news::extractArticle("<html><body>" + html + "</body></html>", article);
  news::Feed feed;
  EXPECT_EQ(news::parseFeed("<rss><channel>" + repeat("<x>", 100000) + "</channel></rss>", "", feed), news::Result::Ok);
  EXPECT_LT(millisSince(start), 5000);
}

TEST(NewsTest, NestedParagraphsScoreInLinearTime) {
  const std::string html =
      "<html><body><div>" + repeat("<p><b>text that is long enough to count. ", 20000) + "</div></body></html>";
  auto start = std::chrono::steady_clock::now();
  news::ExtractedArticle article;
  news::extractArticle(html, article);
  EXPECT_LT(millisSince(start), 2000);
  start = std::chrono::steady_clock::now();
  sanitized(html);
  EXPECT_LT(millisSince(start), 2000);
}

TEST(NewsTest, ManyCloseTagsUnderDeepNestingAreQuick) {
  // A close tag that matches nothing could scan the whole open-element
  // stack (at most kMaxDepth deep): up to 256 x 200,000 compares.
  // Close tags are checked against a hash of each open name first.
  for (const char* open : {"<a>", "<zy>"}) {
    const std::string html = repeat(open, 256) + repeat("</zz>", 1024 * 1024 / 5);
    const auto start = std::chrono::steady_clock::now();
    news::Markup m;
    ASSERT_EQ(m.parse(html, true), news::Result::Ok);
    sanitized(html);
    EXPECT_LT(millisSince(start), 2000) << open;
  }
}

TEST(NewsTest, ManyAttributesAreQuickAndBounded) {
  std::string tag = "<p";
  for (int k = 0; k < 100000; k++) tag += " a" + std::to_string(k) + "=1";
  const std::string html = repeat(tag + ">x</p>", 2);
  const auto start = std::chrono::steady_clock::now();
  news::Markup m;
  ASSERT_EQ(m.parse(html, true), news::Result::Ok);
  EXPECT_LT(millisSince(start), 2000);
  const news::NodeId p = m.firstChild(m.root());
  ASSERT_NE(p, news::kNoNode);
  EXPECT_EQ(m.attrCount(p), news::Markup::kMaxElementAttrs);
}

TEST(NewsTest, ExtractsTheArticleFixture) {
  news::ExtractedArticle article;
  ASSERT_EQ(news::extractArticle(readFixture("article.html"), article), news::Result::Ok);
  EXPECT_EQ(str(article.title), "Story 42: the full text");
}

// A hostile 1 MB page and a hostile feed with only 6 MB of "PSRAM": each
// must finish or fail with NoMemory, never abort (the host allocator aborts
// exactly where the device's would).
TEST(NewsTest, HostileInputFailsGracefullyInSmallPsram) {
  const size_t before = pim::hostPsramInUse;
  const std::string page =
      "<html><body>" + repeat("<p a=1 b=2 c=3>&amp;&lt;<b>x</b></p>", 1024 * 1024 / 38) + "</body></html>";
  const std::string feed = "<rss><channel>" +
                           repeat("<item><guid>g</guid><description>" + repeat("&lt;b&gt;", 2600) +
                                      "</description><x a=1 b=2 c=3/><x/><x/></item>",
                                  200) +
                           "</channel></rss>";
  const std::string atom = "<feed><entry><id>1</id><content>" + repeat("<", 400000) + "</content><summary>" +
                           repeat("&amp;", 100000) + "</summary></entry></feed>";
  for (const size_t limit : {size_t{6} << 20, size_t{3} << 20, size_t{1} << 20, size_t{100} << 10}) {
    SCOPED_TRACE(limit);
    PsramLimit psram(limit);
    news::ExtractedArticle article;
    const news::Result a = news::extractArticle(page, article);
    EXPECT_TRUE(a == news::Result::Ok || a == news::Result::Invalid || a == news::Result::NoMemory);
    news::Feed f;
    const news::Result r = news::parseFeed(feed, "https://h.example/", f);
    EXPECT_TRUE(r == news::Result::Ok || r == news::Result::NoMemory);
    if (r == news::Result::Ok) {
      for (const news::FeedItem& it : f.items) {
        Str out;
        news::itemBody(it, out);
      }
    }
    news::Feed g;
    const news::Result ra = news::parseFeed(atom, "", g);
    EXPECT_TRUE(ra == news::Result::Ok || ra == news::Result::NoMemory);
    Str text;
    news::decodeBytes(page, "text/html; charset=latin1", text);
  }
  // With enough room the same input parses.
  {
    PsramLimit psram(size_t{6} << 20);
    news::Feed f;
    EXPECT_EQ(news::parseFeed(feed, "https://h.example/", f), news::Result::Ok);
  }
  EXPECT_EQ(pim::hostPsramInUse, before);  // nothing leaked
}

TEST(NewsTest, FileNamesFoldTakenNamesOnce) {
  news::Vec<Str> taken;
  for (int k = 1; k <= 2000; k++) {
    taken.push_back(Str("2026-12-22 SAME") + (k == 1 ? Str() : Str(" (") + Str(std::to_string(k).c_str()) + ")") +
                    ".epub");
  }
  const auto start = std::chrono::steady_clock::now();
  EXPECT_EQ(str(news::articleFileName("same", "2026-12-22", taken, 0)), "2026-12-22 same (2001).epub");
  EXPECT_LT(millisSince(start), 2000);
}
