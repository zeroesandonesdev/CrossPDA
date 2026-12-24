#pragma once

#if CROSSPDA_NEWS

#include <NewsLibrary.h>
#include <NewsStore.h>

#include <cstdint>
#include <string_view>

// The News app's reads and writes of the shared files (feeds.json and each
// feed's index, plugins/news/FORMAT.md), on the loop task. Each call reads
// what it needs from the card and writes it back at once, so nothing is
// held across screens. Changes are refused while a refresh runs (ours or
// the plugin's, by its lock), except the read mark of an article opened
// then: it is noted and saved by the next call once the refresh is over.
namespace news_shelf {

// A feed as the Feeds screen lists it.
struct Feed {
  news::Str name;
  news::Str url;
  news::Str folder;
  news::Str user;
  news::Str password;
  bool fullText = false;
  uint32_t unread = 0;
};

// Where an article is: its feed's URL and folder, and its index key.
struct ArticleRef {
  news::Str url;
  news::Str folder;
  news::Str key;
};

enum class Status : uint8_t {
  Ok,
  Busy,         // our refresh is running: try again after it
  PluginBusy,   // the News plugin's refresh is running (its lock)
  Unreadable,   // feeds.json or the index can't be read: never written over
  Newer,        // written by a newer version: never written over
  Installing,   // the News plugin is being installed: its folder is left alone
  BadUrl,       // not an http or https address
  Duplicate,    // another feed has this URL
  Full,         // 32 feeds already
  NotFound,     // the feed or article is gone (changed on the card meanwhile)
  WriteFailed,  // the card write failed
  NoMemory,
};

struct FeedList {
  news::Load load = news::Load::Ok;
  uint16_t keep = news::kDefaultKeep;
  uint8_t sleepHours = 0;  // Refresh at sleep (app.json), 0: Off
  news::Vec<Feed> feeds;
  uint32_t unread = 0;  // every feed's
};

// True while our refresh or the plugin's runs.
bool refreshRunning();
// Busy (ours), PluginBusy (the plugin's lock) or Ok.
Status refreshStatus();
// feeds.json, with each feed's unread count when `counts` (each index is
// read for it).
void loadFeeds(FeedList& out, bool counts = true);
// The articles All lists at most: the newest.
constexpr size_t kMaxAllArticles = 500;
// The articles of feed `feed` (its place in `feeds`), or of every feed when
// it is negative (the newest kMaxAllArticles), newest first. A feed whose
// index can't be read is left out.
void loadArticles(const news::Vec<Feed>& feeds, int feed, news::Vec<news::ArticleRow>& out);
// The name a feed is shown by: its URL when the name is empty (FORMAT.md).
inline const news::Str& shownName(const Feed& feed) { return feed.name.empty() ? feed.url : feed.name; }

// Article marks (news-reading "Marks and keeping").
Status setRead(const ArticleRef& article, bool read);
// Opening an article: marks it read now, or after the running refresh (or
// the failed write) by the next call that reads the card.
void markOpened(const ArticleRef& article);
// Saves the marks still waiting, unless a refresh runs. Before sleep.
void savePendingMarks();
// Loop task: stops our refresh before something else takes the radio and
// the card (sleep, the web server, the Wi-Fi screens), then saves the marks
// it held back. False if it still runs after `waitMs` (it then writes
// nothing more and leaves Wi-Fi to its new owner).
bool stopRefresh(unsigned long waitMs);
// How long stopRefresh() waits: a read waiting at the moment ends in 10 s.
constexpr unsigned long kStopWaitMs = 12000;
Status setKept(const ArticleRef& article, bool kept);
// Removes the file and marks the entry removed, so it isn't fetched again.
Status deleteArticle(const ArticleRef& article);

// The feed list (news-feeds "Feed list"). `place` and `url` name the feed as
// listed; a feed that moved meanwhile is NotFound.
struct FeedFields {
  news::Str name;
  news::Str url;
  news::Str user;
  news::Str password;
  bool fullText = false;
};
Status addFeed(const FeedFields& fields);
// A rename keeps the folder; a new URL keeps it too, and its index is
// pointed at the new URL so the articles stay and aren't fetched again.
Status editFeed(size_t place, std::string_view url, const FeedFields& fields);
// With `deleteArticles`, its folder's articles and index go too.
Status removeFeed(size_t place, std::string_view url, bool deleteArticles);
// Keep for every feed: 10, 25, 50, 100 or 0 (all).
Status setKeep(uint16_t keep);
// Refresh at sleep: one of news::kSleepRefreshHours (0: Off). Only our own
// refresh blocks it: app.json is the app's alone.
Status setSleepRefresh(uint8_t hours);
// Adds the OPML file's feeds that aren't listed yet: `found` feeds read
// from it, `added` of them new.
Status importOpml(const char* path, size_t& found, size_t& added);

}  // namespace news_shelf

#endif  // CROSSPDA_NEWS
