#if CROSSPDA_NEWS

#include "NewsShelf.h"

#include <Logging.h>

#include "NewsFetch.h"
#include "activities/pim/PimService.h"

namespace news_shelf {

namespace {

using news::Load;
using news::Str;

std::string_view view(const Str& s) { return std::string_view(s.data(), s.size()); }

constexpr size_t kLockCap = 4096;
// Opened while a refresh ran; each needs a trip to the reader, so this is
// never reached in practice (a few bytes of PSRAM each).
constexpr size_t kMaxPending = 256;

news::Vec<ArticleRef>& pending() {
  static news::Vec<ArticleRef> marks;
  return marks;
}

Status statusOf(const Load load) {
  switch (load) {
    case Load::Ok:
      return Status::Ok;
    case Load::Newer:
      return Status::Newer;
    case Load::NoMemory:
      return Status::NoMemory;
    case Load::Installing:
      return Status::Installing;
    case Load::Bad:
    case Load::OtherFeed:
      break;
  }
  return Status::Unreadable;
}

// Reads, changes and writes one feed's index.
template <typename Change>
Status changeIndex(const ArticleRef& article, Change change) {
  news::Fs& fs = news_fetch::loopFs();
  const Str dir = news::feedDir(view(article.folder));
  news::FeedIndex index;
  const Status loaded = statusOf(news::loadIndex(fs, dir, view(article.url), index));
  if (loaded != Status::Ok) return loaded;
  Str file;
  if (!change(index, file)) return Status::NotFound;
  if (index.overflowed()) return Status::NoMemory;
  if (!news::saveIndex(fs, dir, index)) return Status::WriteFailed;
  // A deleted article's file goes once the index no longer lists it, with
  // its reader cache and clippings, as Files deletes a book.
  if (!file.empty() && !fs.removeArticle(news::articlePath(dir, view(file)).c_str())) {
    LOG_ERR("NEWS", "Could not delete %s", file.c_str());
  }
  return Status::Ok;
}

// A failed mark is tried again next time, unless it can never be saved.
bool retryable(const Status s) {
  return s == Status::WriteFailed || s == Status::NoMemory || s == Status::Installing || s == Status::Busy ||
         s == Status::PluginBusy;
}

void applyPending() {
  news::Vec<ArticleRef>& marks = pending();
  if (marks.empty() || refreshRunning()) return;
  size_t left = 0;
  for (ArticleRef& mark : marks) {
    const Status s =
        changeIndex(mark, [&](news::FeedIndex& index, Str&) { return news::setRead(index, view(mark.key), true); });
    if (s == Status::Ok || s == Status::NotFound) continue;
    LOG_ERR("NEWS", "Read mark not saved (%u)", static_cast<unsigned>(s));
    if (retryable(s)) marks[left++] = std::move(mark);
  }
  marks.resize(left);
}

Status loadFeedsFile(news::FeedsFile& feeds, Str& dir) {
  news::Fs& fs = news_fetch::loopFs();
  dir = news::findPluginDir(fs);
  return statusOf(news::loadFeeds(fs, dir, feeds));
}

Status saveFeedsFile(const news::FeedsFile& feeds, Str& dir) {
  news::Fs& fs = news_fetch::loopFs();
  if (!news::saveFeeds(fs, dir, feeds)) return Status::WriteFailed;
  // The plugin's status page lists the feeds, as plugin.js rewrites it after
  // a feed change; it is a convenience, so a failed write is only logged.
  if (!news::saveStatusPage(fs, dir, feeds, nullptr, {})) LOG_ERR("NEWS", "Status page not written");
  return Status::Ok;
}

bool hasUrl(const news::FeedsFile& feeds, const Str& normal, const news::FeedEntry* except) {
  for (const news::FeedEntry& f : feeds.feeds) {
    if (&f != except && news::normalizeUrl(view(f.url)) == normal) return true;
  }
  return false;
}

// The entry listed at `place` with `url`, or null if the file changed since.
news::FeedEntry* entryAt(news::FeedsFile& feeds, const size_t place, const std::string_view url) {
  if (place >= feeds.feeds.size()) return nullptr;
  news::FeedEntry& entry = feeds.feeds[place];
  return news::normalizeUrl(view(entry.url)) == news::normalizeUrl(url) ? &entry : nullptr;
}

// The name a feed is listed by: cleaned, or its URL when blank.
Str feedName(const Str& name, const Str& url) {
  Str cleaned = news::clean(view(name));
  return cleaned.empty() ? url : cleaned;
}

}  // namespace

Status refreshStatus() {
  if (news_fetch::busy()) return Status::Busy;
  news::Fs& fs = news_fetch::loopFs();
  const Str dir = news::findPluginDir(fs);
  if (dir.empty()) return Status::Ok;
  Str path = dir;
  path.append("/");
  path.append(news::kLockName);
  if (!fs.exists(path.c_str())) return Status::Ok;
  Str text;
  if (fs.read(path.c_str(), kLockCap, text) != news::Result::Ok) return Status::Ok;
  // Our refresh's lock is gone once it ends, so any fresh lock is the plugin's.
  return news::lockHeld(view(text), PIM_SERVICE.nowMs(), "") ? Status::PluginBusy : Status::Ok;
}

bool refreshRunning() { return refreshStatus() != Status::Ok; }

void loadFeeds(FeedList& out, const bool counts) {
  applyPending();
  news::Fs& fs = news_fetch::loopFs();
  news::FeedsFile file;
  const Str dir = news::findPluginDir(fs);
  out.load = news::loadFeeds(fs, dir, file);
  out.keep = file.keep;
  news::AppState app;
  news::loadAppState(fs, dir, app);  // defaults when it can't be read
  out.sleepHours = app.sleepHours;
  out.feeds.clear();
  out.unread = 0;
  if (out.load != Load::Ok) return;
  out.feeds.reserve(file.feeds.size());
  for (const news::FeedEntry& entry : file.feeds) {
    Feed feed;
    feed.name = entry.name;
    feed.url = entry.url;
    feed.folder = entry.folder;
    feed.user = entry.user;
    feed.password = entry.password;
    feed.fullText = entry.fullText;
    news::FeedIndex index;
    if (counts && news::loadIndex(fs, news::feedDir(view(entry.folder)), view(entry.url), index) == Load::Ok) {
      feed.unread = news::unreadCount(index);
    }
    out.unread += feed.unread;
    out.feeds.push_back(std::move(feed));
  }
}

void loadArticles(const news::Vec<Feed>& feeds, const int feed, news::Vec<news::ArticleRow>& out) {
  applyPending();
  out.clear();
  news::Fs& fs = news_fetch::loopFs();
  for (size_t i = 0; i < feeds.size(); ++i) {  // at most kMaxFeeds: ids fit uint8_t
    if (feed >= 0 && static_cast<size_t>(feed) != i) continue;
    news::FeedIndex index;
    if (news::loadIndex(fs, news::feedDir(view(feeds[i].folder)), view(feeds[i].url), index) != Load::Ok) continue;
    news::collectArticles(index, static_cast<uint8_t>(i), out);
    // All keeps the newest only: trimmed as it grows, so it never holds
    // every feed's articles at once.
    if (feed < 0 && out.size() > 2 * kMaxAllArticles) {
      news::sortArticles(out);
      out.resize(kMaxAllArticles);
    }
  }
  news::sortArticles(out);
  if (feed < 0 && out.size() > kMaxAllArticles) out.resize(kMaxAllArticles);
}

Status setRead(const ArticleRef& article, const bool read) {
  if (const Status running = refreshStatus(); running != Status::Ok) return running;
  return changeIndex(article,
                     [&](news::FeedIndex& index, Str&) { return news::setRead(index, view(article.key), read); });
}

void markOpened(const ArticleRef& article) {
  const Status s = setRead(article, true);
  if (!retryable(s)) return;
  news::Vec<ArticleRef>& marks = pending();
  if (marks.size() >= kMaxPending) {
    LOG_ERR("NEWS", "Too many read marks waiting; the oldest is dropped");
    marks.erase(marks.begin());
  }
  marks.push_back(article);
}

void savePendingMarks() { applyPending(); }

bool stopRefresh(const unsigned long waitMs) {
  if (!news_fetch::stop(waitMs)) return false;
  applyPending();
  return true;
}

Status setKept(const ArticleRef& article, const bool kept) {
  if (const Status running = refreshStatus(); running != Status::Ok) return running;
  return changeIndex(article,
                     [&](news::FeedIndex& index, Str&) { return news::setKept(index, view(article.key), kept); });
}

Status deleteArticle(const ArticleRef& article) {
  if (const Status running = refreshStatus(); running != Status::Ok) return running;
  return changeIndex(
      article, [&](news::FeedIndex& index, Str& file) { return news::removeArticle(index, view(article.key), file); });
}

Status addFeed(const FeedFields& fields) {
  if (const Status running = refreshStatus(); running != Status::Ok) return running;
  news::FeedsFile feeds;
  Str dir;
  const Status loaded = loadFeedsFile(feeds, dir);
  if (loaded != Status::Ok) return loaded;
  const Str url = news::clean(view(fields.url));
  if (!news::isHttpUrl(view(url))) return Status::BadUrl;
  if (feeds.feeds.size() >= news::kMaxFeeds) return Status::Full;
  if (hasUrl(feeds, news::normalizeUrl(view(url)), nullptr)) return Status::Duplicate;
  if (!feeds.add(view(fields.name), view(url), view(fields.user), view(fields.password), fields.fullText)) {
    return Status::BadUrl;
  }
  return saveFeedsFile(feeds, dir);
}

Status editFeed(const size_t place, const std::string_view url, const FeedFields& fields) {
  if (const Status running = refreshStatus(); running != Status::Ok) return running;
  news::FeedsFile feeds;
  Str dir;
  const Status loaded = loadFeedsFile(feeds, dir);
  if (loaded != Status::Ok) return loaded;
  news::FeedEntry* entry = entryAt(feeds, place, url);
  if (entry == nullptr) return Status::NotFound;
  const Str newUrl = news::clean(view(fields.url));
  if (!news::isHttpUrl(view(newUrl))) return Status::BadUrl;
  const Str normal = news::normalizeUrl(view(newUrl));
  if (hasUrl(feeds, normal, entry)) return Status::Duplicate;
  if (normal != news::normalizeUrl(view(entry->url))) {
    // The folder's index names the feed: point it at the new URL, or the
    // next refresh would refuse the folder as another feed's.
    news::Fs& fs = news_fetch::loopFs();
    const Str folder = news::feedDir(view(entry->folder));
    const Str indexPath = news::articlePath(folder, news::kIndexName);
    const Str partPath = indexPath + ".part";
    if (fs.exists(indexPath.c_str()) || fs.exists(partPath.c_str())) {
      news::FeedIndex index;
      const Status read = statusOf(news::loadIndex(fs, folder, view(entry->url), index));
      if (read != Status::Ok) return read;
      index.setFeed(view(newUrl));
      if (index.overflowed()) return Status::NoMemory;
      if (!news::saveIndex(fs, folder, index)) return Status::WriteFailed;
    }
  }
  entry->name = feedName(fields.name, newUrl);
  entry->url = newUrl;
  entry->user = fields.user;
  entry->password = fields.password;
  entry->fullText = fields.fullText;
  return saveFeedsFile(feeds, dir);
}

Status removeFeed(const size_t place, const std::string_view url, const bool deleteArticles) {
  if (const Status running = refreshStatus(); running != Status::Ok) return running;
  news::FeedsFile feeds;
  Str dir;
  const Status loaded = loadFeedsFile(feeds, dir);
  if (loaded != Status::Ok) return loaded;
  if (entryAt(feeds, place, url) == nullptr) return Status::NotFound;
  const Str folder = feeds.feeds[place].folder;
  feeds.feeds.erase(feeds.feeds.begin() + static_cast<std::ptrdiff_t>(place));
  const Status saved = saveFeedsFile(feeds, dir);
  if (saved != Status::Ok || !deleteArticles) return saved;
  return news::removeFeedFiles(news_fetch::loopFs(), news::feedDir(view(folder))) ? Status::Ok : Status::WriteFailed;
}

Status setKeep(const uint16_t keep) {
  if (const Status running = refreshStatus(); running != Status::Ok) return running;
  news::FeedsFile feeds;
  Str dir;
  const Status loaded = loadFeedsFile(feeds, dir);
  if (loaded != Status::Ok) return loaded;
  feeds.keep = keep;
  return saveFeedsFile(feeds, dir);
}

Status setSleepRefresh(const uint8_t hours) {
  // The worker writes app.json's last refresh as it ends.
  if (news_fetch::busy()) return Status::Busy;
  news::Fs& fs = news_fetch::loopFs();
  const Str dir = news::findPluginDir(fs);
  if (dir.empty()) return Status::NotFound;  // no feeds yet: nothing to refresh
  news::AppState app;
  const Load loaded = news::loadAppState(fs, dir, app);
  if (loaded != Load::Ok && loaded != Load::Bad) return statusOf(loaded);
  app.sleepHours = hours;
  return news::saveAppState(fs, dir, app) ? Status::Ok : Status::WriteFailed;
}

Status importOpml(const char* path, size_t& found, size_t& added) {
  found = 0;
  added = 0;
  if (const Status running = refreshStatus(); running != Status::Ok) return running;
  Str text;
  const news::Result read = news_fetch::loopFs().read(path, news::kOpmlCap, text);
  if (read == news::Result::NoMemory) return Status::NoMemory;
  if (read != news::Result::Ok) return Status::Unreadable;
  news::Vec<news::OpmlFeed> opml;
  if (news::parseOpml(view(text), opml) != news::Result::Ok) return Status::NoMemory;
  found = opml.size();
  news::FeedsFile feeds;
  Str dir;
  const Status loaded = loadFeedsFile(feeds, dir);
  if (loaded != Status::Ok) return loaded;
  added = news::importOpml(feeds, opml);
  return added == 0 ? Status::Ok : saveFeedsFile(feeds, dir);
}

}  // namespace news_shelf

#endif  // CROSSPDA_NEWS
