#if !defined(ARDUINO) || CROSSPDA_NEWS

#include "NewsRefresh.h"

#include <algorithm>

#include "NewsArticle.h"
#include "NewsEpub.h"

namespace news {

namespace {

std::string_view view(const Str& s) { return std::string_view(s.data(), s.size()); }

class FsSink final : public ZipSink {
 public:
  explicit FsSink(Fs& fs) : fs(fs) {}
  bool write(const uint8_t* data, size_t size) override { return fs.write(data, size); }

 private:
  Fs& fs;
};

FeedError fetchError(FetchStatus s) {
  switch (s) {
    case FetchStatus::TooLarge:
      return FeedError::TooLarge;
    case FetchStatus::Redirect:
      return FeedError::Redirect;
    case FetchStatus::NoMemory:
      return FeedError::NoMemory;
    case FetchStatus::Cancelled:
      return FeedError::TimeLimit;
    default:
      return FeedError::Fetch;
  }
}

uint32_t timeLeft(Host& host, uint32_t deadlineMs) {
  const uint32_t now = host.elapsedMs();
  return now < deadlineMs ? deadlineMs - now : 0;
}

// A result names the feed as lists show it: its URL when the name is empty.
const Str& resultName(const FeedEntry& feed) { return feed.name.empty() ? feed.url : feed.name; }

bool expired(Host& host, uint32_t deadlineMs) { return host.cancelled() || host.elapsedMs() >= deadlineMs; }

// The name in `dir` that `path` names (case-folded, as FAT compares), or
// empty when it's elsewhere.
std::string_view sparedFile(const std::string_view path, const std::string_view dir) {
  if (path.size() <= dir.size() + 1 || path[dir.size()] != '/') return {};
  if (fold(path.substr(0, dir.size())) != fold(dir)) return {};
  const std::string_view name = path.substr(dir.size() + 1);
  return name.find('/') == std::string_view::npos ? name : std::string_view();
}

// The readable text of the item's page, when fullText asks for it; `body`
// keeps the feed's text otherwise (plugin.js: "summary kept").
void fullText(const FeedItem& item, const FeedEntry& feed, Net& net, Host& host, Buffers& buffers, uint32_t deadlineMs,
              Str& body) {
  const uint32_t left = timeLeft(host, deadlineMs);
  if (left < kMinRequestMs) return;
  if (buffers.page.capacity() < kPageCap && !tryReserve(buffers.page, kPageCap)) return;
  int status = 0;
  const FetchStatus got = net.get(view(item.link), feed, kPageCap, std::min(left, kRequestLimitMs), buffers.page,
                                  buffers.contentType, status);
  if (got != FetchStatus::Ok) return;
  // The page's own Content-Type first; plugin.js can't see headers there.
  Str html;
  const bool decoded = decodeBytes(view(buffers.page), view(buffers.contentType), html);
  buffers.page.clear();
  if (!decoded || expired(host, deadlineMs)) return;
  ExtractedArticle page;
  if (extractArticle(view(html), page) == Result::Ok && !page.html.empty()) body.swap(page.html);
}

}  // namespace

FeedResult processFeed(const FeedEntry& feed, uint16_t keep, std::string_view bytes, std::string_view contentType,
                       Fs& fs, Net& net, Host& host, Buffers& buffers, uint32_t deadlineMs) {
  FeedResult result;
  result.name = resultName(feed);
  // Stops before anything is written (between parse stages, which can take
  // seconds on a big feed).
  const auto stopNow = [&] {
    if (!expired(host, deadlineMs)) return false;
    result.error = host.cancelled() ? FeedError::Cancelled : FeedError::TimeLimit;
    return true;
  };
  Feed parsed;
  {
    Str xml;
    if (!decodeBytes(bytes, contentType, xml)) {
      result.error = FeedError::NoMemory;
      return result;
    }
    if (stopNow()) return result;
    const Result r = parseFeed(view(xml), view(feed.url), parsed);
    if (r != Result::Ok) {
      result.error = r == Result::NoMemory ? FeedError::NoMemory : FeedError::NotFeed;
      return result;
    }
  }
  if (stopNow()) return result;
  Str dir(kNewsRoot);
  if (!fs.mkdir(dir.c_str())) {
    result.error = FeedError::Write;
    return result;
  }
  dir.push_back('/');
  dir.append(feed.folder);
  if (!fs.mkdir(dir.c_str())) {
    result.error = FeedError::Write;
    return result;
  }
  // An index that can't be read is never written over.
  FeedIndex index;
  switch (loadIndex(fs, dir, view(feed.url), index)) {
    case Load::Ok:
      break;
    case Load::OtherFeed:
      result.error = FeedError::OtherFeed;
      return result;
    case Load::NoMemory:
      result.error = FeedError::NoMemory;
      return result;
    default:
      result.error = FeedError::Index;
      return result;
  }
  if (stopNow()) return result;

  Vec<NewItem> fresh;
  index.newItems(parsed.items, fresh);
  // The index holds at most kMaxIndexEntries; what doesn't fit waits.
  const size_t fits = index.makeRoom(fresh.size());
  const bool full = fits < fresh.size();
  fresh.resize(fits);
  const int64_t nowMs = host.nowMs();
  const Str now = isoFromMs(nowMs);
  // Never more new ones than the feed keeps; the rest are noted, not fetched.
  const size_t take = keep != 0 ? std::min<size_t>(keep, fresh.size()) : fresh.size();
  for (size_t i = take; i < fresh.size(); i++) index.recordSkipped(*fresh[i].item, view(fresh[i].key), view(now));
  if (index.overflowed()) {
    result.error = FeedError::NoMemory;  // nothing fetched, the index left as it was
    return result;
  }
  // Names in use: the folder's, and every file the index names, so keeping
  // never deletes a file two entries share. EPUBs a cut refresh left half
  // written are removed.
  Vec<Str> listed;
  fs.list(dir.c_str(), listed);
  Vec<Str> taken;
  for (const Str& name : listed) {
    if (name.size() > 10 && fold(view(name).substr(name.size() - 10)) == ".epub.part") {
      Str path = dir;
      path.push_back('/');
      path.append(name);
      fs.remove(path.c_str());
    } else {
      taken.push_back(name);
    }
  }
  index.takenNames(taken);

  bool stopped = false;  // a write failed: no keeping, as plugin.js
  Vec<Str> unsaved;      // saved articles the index file doesn't list yet
  const auto removeArticle = [&](const Str& name) {
    Str path = dir;
    path.push_back('/');
    path.append(name);
    fs.removeArticle(path.c_str());
  };
  for (size_t i = 0; i < take; i++) {
    if (expired(host, deadlineMs)) {
      result.error = host.cancelled() ? FeedError::Cancelled : FeedError::TimeLimit;
      break;
    }
    const FeedItem& item = *fresh[i].item;
    Article article;
    if (!itemBody(item, article.bodyXhtml)) {
      result.error = FeedError::NoMemory;
      stopped = true;
      break;
    }
    if (feed.fullText && summaryOnly(item) && isHttpUrl(view(item.link))) {
      fullText(item, feed, net, host, buffers, deadlineMs, article.bodyXhtml);
    }
    article.key = fresh[i].key;
    article.title = item.title;
    article.feedName = feed.name;
    article.author = item.author;
    article.date = item.date;
    article.link = item.link;
    article.language = parsed.language;
    const Str name = articleFileName(view(item.title), view(item.date), taken, nowMs);
    Str path = dir;
    path.push_back('/');
    path.append(name);
    // Written under a .part name and moved into place, so a power cut never
    // leaves a cut EPUB under an article's name.
    Str part = path;
    part.append(".part");
    bool ok = fs.create(part.c_str());
    if (ok) {
      FsSink sink(fs);
      ok = writeEpub(article, nowMs, sink);
      ok = fs.close() && ok;
    }
    ok = ok && fs.replace(part.c_str(), path.c_str());
    if (!ok) {
      fs.remove(part.c_str());
      fs.remove(path.c_str());
      result.error = FeedError::Write;
      stopped = true;
      break;
    }
    taken.push_back(name);
    if (!index.record(item, view(fresh[i].key), view(name), view(now))) {
      // No entry, no file: it is fetched again next time.
      fs.remove(path.c_str());
      result.error = FeedError::NoMemory;
      stopped = true;
      break;
    }
    unsaved.push_back(name);
    result.added++;
    // Saved as it goes, so a stopped refresh doesn't fetch these again.
    if (result.added % kIndexEvery == 0 && saveIndex(fs, dir, index)) unsaved.clear();
  }
  if (!stopped) {
    Vec<Str> remove;
    index.applyKeeping(keep, remove, sparedFile(host.sparedPath(), view(dir)));
    for (const Str& file : remove) removeArticle(file);
    result.removed = static_cast<uint16_t>(remove.size());
    index.prune(parsed.items);
  }
  // However the feed ended, the articles already saved are in the index; if
  // it can't be written, the articles it would list go too (never a file
  // without its entry).
  if (!saveIndex(fs, dir, index)) {
    for (const Str& name : unsaved) removeArticle(name);
    result.added = static_cast<uint16_t>(result.added - unsaved.size());
    if (result.error == FeedError::None || result.error == FeedError::Write) {
      result.error = index.overflowed() ? FeedError::NoMemory : FeedError::Write;
    }
  } else {
    if (full && result.error == FeedError::None) result.error = FeedError::IndexFull;
    // plugin.js notes the latest titles of a feed that didn't fail.
    const FeedError e = result.error;
    if (e == FeedError::None || e == FeedError::IndexFull || e == FeedError::TimeLimit || e == FeedError::Cancelled) {
      Vec<Str> titles;
      index.latestTitles(titles);
      if (titles.size() > kLatestTitles) titles.resize(kLatestTitles);
      result.latest.swap(titles);
      result.hasLatest = true;
    }
  }
  return result;
}

bool sleepRefreshDue(const uint8_t hours, const int64_t lastMs, const int64_t nowMs, const int64_t lastAttemptMs) {
  constexpr int64_t kHourMs = 3600000;
  if (hours == 0 || nowMs < kEarliestClockMs) return false;
  // The retry wait is min(interval, 1 h): an hour, as no interval is shorter.
  if (lastAttemptMs > 0 && lastAttemptMs <= nowMs && nowMs - lastAttemptMs < kHourMs) return false;
  return lastMs > nowMs || nowMs - lastMs >= static_cast<int64_t>(hours) * kHourMs;
}

bool hasFeedsToRefresh(Fs& fs, const Str& pluginDir) {
  if (pluginDir.empty()) return false;
  FeedsFile feeds;
  return loadFeeds(fs, pluginDir, feeds) == Load::Ok && !feeds.feeds.empty();
}

bool sleepRunReachedFeeds(const RunResult& run) {
  return std::any_of(run.feeds.begin(), run.feeds.end(), [](const FeedResult& f) {
    return f.error != FeedError::Cancelled && f.error != FeedError::TimeLimit;
  });
}

void runRefresh(Fs& fs, Net& net, Host& host, std::string_view token, Buffers& buffers, RunResult& out) {
  out = RunResult();
  const Str pluginDir = findPluginDir(fs);
  FeedsFile feeds;
  switch (loadFeeds(fs, pluginDir, feeds)) {
    case Load::Ok:
      break;
    case Load::Newer:
      out.error = RunError::FeedsNewer;
      return;
    case Load::NoMemory:
      out.error = RunError::NoMemory;
      return;
    default:
      out.error = RunError::FeedsUnreadable;
      return;
  }
  if (feeds.feeds.empty()) {
    out.error = RunError::NoFeeds;
    return;
  }
  if (buffers.feed.capacity() < kFeedCap && !tryReserve(buffers.feed, kFeedCap)) {
    out.error = RunError::NoMemory;
    return;
  }
  if (!net.connect()) {
    out.error = host.cancelled() ? RunError::Cancelled : RunError::NoWifi;
    return;
  }
  if (host.nowMs() < kEarliestClockMs) {
    out.error = RunError::ClockUnset;
    return;
  }
  if (!takeLock(fs, pluginDir, host.nowMs(), token)) {
    out.error = RunError::Locked;
    return;
  }
  out.feeds.reserve(feeds.feeds.size());
  for (size_t i = 0; i < feeds.feeds.size(); i++) {
    const FeedEntry& feed = feeds.feeds[i];
    if (host.cancelled() || host.elapsedMs() >= kRunLimitMs) {
      FeedResult skipped;
      skipped.name = resultName(feed);
      skipped.error = host.cancelled() ? FeedError::Cancelled : FeedError::TimeLimit;
      out.feeds.push_back(std::move(skipped));
      continue;
    }
    host.onFeed(i, feeds.feeds.size());
    renewLock(fs, pluginDir, host.nowMs(), token);
    const uint32_t deadline = std::min(kRunLimitMs, host.elapsedMs() + kFeedLimitMs);
    int status = 0;
    const FetchStatus got = net.get(view(feed.url), feed, kFeedCap, std::min(timeLeft(host, deadline), kRequestLimitMs),
                                    buffers.feed, buffers.contentType, status);
    FeedResult r;
    if (got == FetchStatus::Ok) {
      r = processFeed(feed, feeds.keep, view(buffers.feed), view(buffers.contentType), fs, net, host, buffers,
                      deadline);
    } else {
      r.name = resultName(feed);
      r.error = got == FetchStatus::Cancelled && host.cancelled() ? FeedError::Cancelled : fetchError(got);
      r.status = status;
    }
    buffers.feed.clear();
    out.added += r.added;
    out.feeds.push_back(std::move(r));
  }
  // plugin.js saveStatus(): the status page with this run's time and titles.
  Vec<FeedTitles> fresh;
  for (size_t i = 0; i < out.feeds.size() && i < feeds.feeds.size(); i++) {
    if (!out.feeds[i].hasLatest) continue;
    fresh.push_back({feeds.feeds[i].url, std::move(out.feeds[i].latest)});
    out.feeds[i].latest.clear();
  }
  // A cancelled run that read no feed leaves the last refresh's time.
  const Str when = lastRunText(host.nowMs() + host.localOffsetMs());
  const bool counts = !fresh.empty() || !host.cancelled();
  saveStatusPage(fs, pluginDir, feeds, counts ? &when : nullptr, fresh);
  releaseLock(fs, pluginDir);
  if (host.cancelled()) out.error = RunError::Cancelled;
}

}  // namespace news

#endif
