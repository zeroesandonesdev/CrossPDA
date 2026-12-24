// lib/News NewsLibrary: what the News app lists and changes in an index
// (openspec news-reader D4): articles newest first, unread counts, and the
// read, kept and delete marks; removing a feed's files.
#include <NewsLibrary.h>
#include <gtest/gtest.h>

#include <map>
#include <set>
#include <string>
#include <vector>

using news::Str;

namespace {

std::string str(const Str& s) { return std::string(s.data(), s.size()); }

// An index as the plugin writes it: two articles on the card, one removed.
constexpr const char* kIndex = R"({"format":1,"feed":"https://example.com/feed","items":{
  "a":{"file":"2026-12-20 Old.epub","title":"Old","date":"2026-12-20T08:00:00.000Z","read":true,"kept":false},
  "b":{"file":"2026-12-24 New.epub","title":"New","date":"2026-12-24T08:00:00.000Z","read":false,"kept":false},
  "c":{"removed":true,"title":"Gone","date":"2026-12-01T08:00:00.000Z"},
  "d":{"file":"2026-12-24 Same.epub","title":"Same day","date":"2026-12-24T08:00:00.000Z"}}})";

void loadIndex(news::FeedIndex& index, const char* text = kIndex) {
  ASSERT_EQ(index.parse(text, "https://example.com/feed"), news::Load::Ok);
}

// A card of named files, for removeFeedFiles and feeds.json.
class MemFs : public news::Fs {
 public:
  std::set<std::string> files;
  std::set<std::string> dirs{"/News", "/News/Feed"};
  std::map<std::string, std::string> data;  // the files written
  std::set<std::string> stuck;              // files the card won't delete
  std::vector<std::string> articlesRemoved;

  news::Result read(const char* path, size_t, Str& out) override {
    const auto it = data.find(path);
    if (it == data.end()) return news::Result::Invalid;
    out.assign(it->second.data(), it->second.size());
    return news::Result::Ok;
  }
  bool exists(const char* path) override { return files.count(path) || dirs.count(path); }
  bool mkdir(const char* path) override { return dirs.insert(path).second || true; }
  bool remove(const char* path) override {
    if (stuck.count(path)) return false;
    data.erase(path);
    return files.erase(path) > 0;
  }
  bool removeArticle(const char* path) override {
    articlesRemoved.emplace_back(path);
    return remove(path);
  }
  bool rmdir(const char* path) override {
    const std::string prefix = std::string(path) + "/";
    for (const std::string& f : files) {
      if (f.rfind(prefix, 0) == 0) return false;  // not empty
    }
    return dirs.erase(path) > 0;
  }
  bool list(const char* dir, news::Vec<Str>& names) override {
    names.clear();
    const std::string prefix = std::string(dir) + "/";
    for (const std::string& f : files) {
      if (f.rfind(prefix, 0) == 0) names.emplace_back(f.substr(prefix.size()).c_str());
    }
    return true;
  }
  bool create(const char* path) override {
    open = path;
    files.insert(open);
    data[open].clear();
    return true;
  }
  bool write(const uint8_t* bytes, size_t size) override {
    data[open].append(reinterpret_cast<const char*>(bytes), size);
    return true;
  }
  bool close() override { return true; }
  bool replace(const char* from, const char* to) override {
    if (!files.count(from)) return false;
    data[to] = data[from];
    data.erase(from);
    files.erase(from);
    files.insert(to);
    return true;
  }

 private:
  std::string open;
};

}  // namespace

TEST(NewsLibraryTest, ArticlesAreTheEntriesWithFilesNewestFirst) {
  news::FeedIndex index;
  loadIndex(index);
  news::Vec<news::ArticleRow> rows;
  news::collectArticles(index, 3, rows);
  news::sortArticles(rows);
  ASSERT_EQ(rows.size(), 3u);  // the removed entry isn't listed
  // Equal dates by key, as keeping orders them.
  EXPECT_EQ(str(rows[0].key), "b");
  EXPECT_EQ(str(rows[1].key), "d");
  EXPECT_EQ(str(rows[2].key), "a");
  EXPECT_EQ(str(rows[0].file), "2026-12-24 New.epub");
  EXPECT_EQ(str(rows[0].title), "New");
  EXPECT_EQ(rows[0].feed, 3);
  EXPECT_FALSE(rows[0].read);
  EXPECT_TRUE(rows[2].read);
}

// All articles: every feed's rows merged into one newest-first list.
TEST(NewsLibraryTest, AllMergesFeedsByDate) {
  news::FeedIndex first;
  loadIndex(first);
  news::FeedIndex second;
  ASSERT_EQ(second.parse(R"({"format":1,"feed":"https://other.org/rss","items":{
    "x":{"file":"2026-12-22 Middle.epub","title":"Middle","date":"2026-12-22T08:00:00.000Z"},
    "y":{"file":"2026-12-25 Newest.epub","title":"Newest","date":"2026-12-25T08:00:00.000Z"}}})",
                         "https://other.org/rss"),
            news::Load::Ok);
  news::Vec<news::ArticleRow> rows;
  news::collectArticles(first, 0, rows);
  news::collectArticles(second, 1, rows);
  news::sortArticles(rows);
  ASSERT_EQ(rows.size(), 5u);
  EXPECT_EQ(str(rows[0].key), "y");
  EXPECT_EQ(rows[0].feed, 1);
  EXPECT_EQ(str(rows[1].key), "b");
  EXPECT_EQ(str(rows[3].key), "x");
  EXPECT_EQ(str(rows[4].key), "a");
}

// Spec news-reading "Unread count" and "Marking unread".
TEST(NewsLibraryTest, UnreadCountFollowsReadMarks) {
  news::FeedIndex index;
  loadIndex(index);
  EXPECT_EQ(news::unreadCount(index), 2u);  // b and d; the removed entry doesn't count
  ASSERT_TRUE(news::setRead(index, "b", true));
  EXPECT_EQ(news::unreadCount(index), 1u);
  ASSERT_TRUE(news::setRead(index, "a", false));
  EXPECT_EQ(news::unreadCount(index), 2u);
  EXPECT_FALSE(news::setRead(index, "c", true));        // removed: no article
  EXPECT_FALSE(news::setRead(index, "missing", true));  // and no entry is made
  EXPECT_FALSE(index.items()["missing"].is<JsonObject>());
  EXPECT_FALSE(index.overflowed());
}

TEST(NewsLibraryTest, KeepingMarkSurvivesKeeping) {
  news::FeedIndex index;
  loadIndex(index);
  ASSERT_TRUE(news::setKept(index, "a", true));
  news::Vec<Str> remove;
  index.applyKeeping(1, remove);  // keep the newest one: b; a is kept
  news::Vec<news::ArticleRow> rows;
  news::collectArticles(index, 0, rows);
  news::sortArticles(rows);
  ASSERT_EQ(rows.size(), 2u);
  EXPECT_EQ(str(rows[0].key), "b");
  EXPECT_EQ(str(rows[1].key), "a");
  EXPECT_TRUE(rows[1].kept);
  ASSERT_TRUE(news::setKept(index, "a", false));
  EXPECT_FALSE(index.items()["a"]["kept"].as<bool>());
}

// Deleting: the entry stays as removed, so the article isn't fetched again.
TEST(NewsLibraryTest, DeleteMarksTheEntryRemoved) {
  news::FeedIndex index;
  loadIndex(index);
  ASSERT_TRUE(news::setKept(index, "b", true));
  Str file;
  ASSERT_TRUE(news::removeArticle(index, "b", file));
  EXPECT_EQ(str(file), "2026-12-24 New.epub");
  EXPECT_TRUE(index.has("b"));
  EXPECT_TRUE(index.items()["b"]["removed"].as<bool>());
  EXPECT_FALSE(index.items()["b"]["kept"].as<bool>());
  EXPECT_TRUE(index.items()["b"]["file"].isNull());
  EXPECT_EQ(news::unreadCount(index), 1u);
  EXPECT_FALSE(news::removeArticle(index, "b", file));  // already gone
  EXPECT_TRUE(file.empty());
}

// A file name that isn't a plain article name is never handed out for deleting.
TEST(NewsLibraryTest, DeleteNeverNamesOtherFiles) {
  news::FeedIndex index;
  loadIndex(index, R"({"format":1,"feed":"https://example.com/feed","items":{
    "p":{"file":"../feeds.json","title":"Bad"},"n":{"file":7,"title":"Number"}}})");
  Str file;
  ASSERT_TRUE(news::removeArticle(index, "p", file));
  EXPECT_TRUE(file.empty());
  news::Vec<news::ArticleRow> rows;
  news::collectArticles(index, 0, rows);
  EXPECT_TRUE(rows.empty());  // a number is no file to open
  EXPECT_FALSE(news::setRead(index, "n", true));
}

TEST(NewsLibraryTest, MissingFieldsReadAsEmpty) {
  news::FeedIndex index;
  loadIndex(index, R"({"format":1,"feed":"https://example.com/feed","items":{"k":{"file":"a.epub"}}})");
  news::Vec<news::ArticleRow> rows;
  news::collectArticles(index, 0, rows);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_TRUE(rows[0].title.empty());
  EXPECT_TRUE(rows[0].date.empty());
  EXPECT_FALSE(rows[0].read);
  EXPECT_FALSE(rows[0].kept);
}

TEST(NewsLibraryTest, Paths) {
  EXPECT_EQ(str(news::feedDir("BBC News")), "/News/BBC News");
  EXPECT_EQ(str(news::articlePath(news::feedDir("BBC News"), "a.epub")), "/News/BBC News/a.epub");
}

// Removing a feed with its articles: articles and index go; the user's own
// files stay, and so does the folder then.
TEST(NewsLibraryTest, RemovingFeedFilesSparesOtherFiles) {
  MemFs fs;
  fs.files = {"/News/Feed/2026-12-24 A.epub", "/News/Feed/news-index.json", "/News/Feed/news-index.json.part",
              "/News/Feed/notes.txt", "/News/Other/keep.epub"};
  ASSERT_TRUE(news::removeFeedFiles(fs, news::feedDir("Feed")));
  EXPECT_EQ(fs.files, (std::set<std::string>{"/News/Feed/notes.txt", "/News/Other/keep.epub"}));
  EXPECT_TRUE(fs.dirs.count("/News/Feed"));
  fs.files.erase("/News/Feed/notes.txt");
  fs.files.insert("/News/Feed/b.epub");
  ASSERT_TRUE(news::removeFeedFiles(fs, news::feedDir("Feed")));
  EXPECT_FALSE(fs.dirs.count("/News/Feed"));
  EXPECT_TRUE(news::removeFeedFiles(fs, news::feedDir("Never")));  // nothing there
}

// Editing a feed's URL points its index at the new one, so the folder isn't
// refused as another feed's and its articles stay.
TEST(NewsLibraryTest, IndexFollowsAnEditedUrl) {
  news::FeedIndex index;
  loadIndex(index);
  index.setFeed("https://example.com/new-feed");
  Str text;
  ASSERT_TRUE(index.serialize(text));
  news::FeedIndex again;
  EXPECT_EQ(again.parse(std::string_view(text.data(), text.size()), "https://example.com/feed"), news::Load::OtherFeed);
  ASSERT_EQ(again.parse(std::string_view(text.data(), text.size()), "https://EXAMPLE.com/new-feed"), news::Load::Ok);
  EXPECT_EQ(news::unreadCount(again), 2u);
}

// Article files go through the card's article hook (the firmware drops
// their reader caches and clippings); the index doesn't.
TEST(NewsLibraryTest, RemovingFeedFilesUsesTheArticleHook) {
  MemFs fs;
  fs.files = {"/News/Feed/2026-12-24 A.epub", "/News/Feed/news-index.json"};
  ASSERT_TRUE(news::removeFeedFiles(fs, news::feedDir("Feed")));
  EXPECT_EQ(fs.articlesRemoved, std::vector<std::string>{"/News/Feed/2026-12-24 A.epub"});
}

// Removing a feed saves feeds.json first: an article the card won't delete
// fails the file removal, but the feed is gone from the list (the screen
// reads it again after WriteFailed).
TEST(NewsLibraryTest, RemovedFeedStaysGoneWhenAnArticleCantBeDeleted) {
  MemFs fs;
  Str dir("/plugins/news");
  fs.dirs.insert(str(dir));
  news::FeedsFile feeds;
  ASSERT_TRUE(feeds.add("Feed", "https://example.com/feed"));
  ASSERT_TRUE(feeds.add("Other", "https://other.org/rss"));
  ASSERT_TRUE(news::saveFeeds(fs, dir, feeds));
  const Str folder = feeds.feeds[0].folder;
  const Str feedDir = news::feedDir(std::string_view(folder.data(), folder.size()));
  const std::string stuck = str(news::articlePath(feedDir, "2026-12-24 A.epub"));
  fs.files.insert(stuck);
  fs.files.insert(str(news::articlePath(feedDir, "news-index.json")));
  fs.stuck.insert(stuck);

  feeds.feeds.erase(feeds.feeds.begin());
  ASSERT_TRUE(news::saveFeeds(fs, dir, feeds));
  EXPECT_FALSE(news::removeFeedFiles(fs, feedDir));

  news::FeedsFile again;
  ASSERT_EQ(news::loadFeeds(fs, dir, again), news::Load::Ok);
  ASSERT_EQ(again.feeds.size(), 1u);
  EXPECT_EQ(str(again.feeds[0].name), "Other");
  EXPECT_TRUE(fs.files.count(stuck));
}
