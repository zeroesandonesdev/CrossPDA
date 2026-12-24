#pragma once

// The shared News files (plugins/news/FORMAT.md "Feed file", "Index",
// "Keeping", "Refresh lock"): feeds.json, each feed's news-index.json, OPML
// import and the refresh lock, as news-core.js and plugin.js handle them.
// Card access goes through Fs, so the PC tests run on memory.
#include <cstdint>
#include <string_view>

#include "NewsFeed.h"
#include "NewsJson.h"

namespace news {

constexpr double kFormat = 1;
constexpr size_t kMaxFeeds = 32;
constexpr uint16_t kDefaultKeep = 50;
constexpr size_t kMaxRemovedEntries = 2000;
// Entries in one index (FORMAT.md "Index"): ArduinoJson on the device has
// 65,535 slots per document, about 16 per entry, so this leaves room for
// unknown fields.
constexpr size_t kMaxIndexEntries = 2500;
constexpr const char* kNewsRoot = "/News";
constexpr const char* kIndexName = "news-index.json";
constexpr const char* kFeedsName = "feeds.json";
constexpr const char* kLockName = "refresh.lock";
// The firmware's plugin roots in scan order (src/util/PluginLocations.h,
// checked against it where both are compiled).
constexpr const char* kPluginRoots[] = {"/.crosspoint/plugins", "/plugins", "/.plugins"};
constexpr size_t kPluginRootCount = sizeof(kPluginRoots) / sizeof(kPluginRoots[0]);
// Read limits: an index with Keep All grows past the plugin's 256 KB.
constexpr size_t kFeedsFileCap = 256 * 1024;
constexpr size_t kIndexCap = 2 * 1024 * 1024;
constexpr size_t kOpmlCap = 1024 * 1024;
constexpr int64_t kLockStaleMs = 10 * 60 * 1000;

// The card. Paths are absolute; one file is written at a time.
class Fs {
 public:
  virtual ~Fs() = default;
  // The whole file into `out`: Invalid when it is missing, unreadable or
  // larger than `cap`; NoMemory when PSRAM has no room for it.
  virtual Result read(const char* path, size_t cap, Str& out) = 0;
  virtual bool exists(const char* path) = 0;
  // True when the folder exists afterwards.
  virtual bool mkdir(const char* path) = 0;
  virtual bool remove(const char* path) = 0;
  // Removes an empty folder.
  virtual bool rmdir(const char* path) = 0;
  // The names in a folder, files and folders alike.
  virtual bool list(const char* dir, Vec<Str>& names) = 0;
  // Creates (or empties) `path` for writing.
  virtual bool create(const char* path) = 0;
  virtual bool write(const uint8_t* data, size_t size) = 0;
  // Ends the write; false when the data may not all be on the card.
  virtual bool close() = 0;
  // Moves `from` over `to`, replacing it.
  virtual bool replace(const char* from, const char* to) = 0;
  // Deletes an article's EPUB (keeping, deleting a feed's files). The
  // firmware also drops the book's reader cache and clippings.
  virtual bool removeArticle(const char* path) { return remove(path); }
};

// Writes `<path>.part`, then moves it over `path` (the card's replace keeps
// the old file as `<path>.bak` until the move is done; readers recover
// from either). A failed write removes the part.
bool writeWhole(Fs& fs, const Str& path, std::string_view data);

// FORMAT.md "Feed file" normalizeUrl(): scheme and host case-folded.
Str normalizeUrl(std::string_view url);
// A JavaScript /^https?:\/\//i match.
bool isHttpUrl(std::string_view url);
// news-core.js isArticleFile(): a name keeping may delete (one component,
// .epub, no dot start, "..", slash or control character).
bool isArticleFile(std::string_view name);

enum class Load : uint8_t {
  Ok,
  Bad,        // not JSON (or too deep or large): never written
  Newer,      // a format this version doesn't know: never written
  OtherFeed,  // an index naming another feed
  NoMemory,
  Installing,  // the plugin folder is being installed (its .installing marker): left alone
};

struct FeedEntry {
  Str name;
  Str url;
  Str user;
  Str password;
  bool fullText = false;
  Str folder;
  // The entry as read, written back with its unknown fields; null for a
  // feed added here. Points into its FeedsFile.
  JsonVariantConst extra;
};

// feeds.json (news-core.js parseFeedsFile, serializeFeedsFile, addFeed).
// Not copyable: entries point into the parsed document.
class FeedsFile {
 public:
  FeedsFile() : doc(jsonAllocator()) {}
  FeedsFile(const FeedsFile&) = delete;
  FeedsFile& operator=(const FeedsFile&) = delete;

  // Blank text is an empty list. Anything but Ok leaves the list empty and
  // not writable.
  Load parse(std::string_view text);
  // False after a failed parse: saveFeeds() refuses, so a file this version
  // can't read (or a newer one) is never overwritten.
  bool writable() const { return canSave; }
  // JSON.stringify(file, null, 2) + "\n"; false when PSRAM runs out.
  bool serialize(Str& out) const;
  // Adds a feed unless 32 are used, its URL isn't http(s) or a feed has the
  // same normalised URL; true if added.
  bool add(std::string_view name, std::string_view url, std::string_view user = "", std::string_view password = "",
           bool fullText = false);
  // The folder a feed named `name` gets (FORMAT.md "folder").
  Str freeFolder(std::string_view name, const FeedEntry* except = nullptr) const;

  uint16_t keep = kDefaultKeep;
  Vec<FeedEntry> feeds;
  // Entries not used (bad URLs, past 32), written back after the used ones.
  Vec<JsonVariantConst> ignored;

 private:
  JsonDocument doc;
  bool canSave = true;
};

struct OpmlFeed {
  Str name;
  Str url;
};
// The feeds of an OPML file (news-core.js parseOpml); NoMemory when PSRAM
// runs out.
Result parseOpml(std::string_view text, Vec<OpmlFeed>& out);
// Adds each through FeedsFile::add (so known URLs are skipped); returns how
// many were added.
size_t importOpml(FeedsFile& feeds, const Vec<OpmlFeed>& found);

// Where feeds.json lives: the first plugin root holding a news folder;
// `dir` is "<root>/news", or empty when there is none yet. The firmware's
// Plugins switch doesn't apply: the app's feeds stay usable with it off.
Str findPluginDir(Fs& fs);
// Reads `<dir>/feeds.json` (none: an empty list; `dir` empty: an empty
// list). A cut replace is recovered: with no feeds.json, the .bak, then the
// .part, whichever reads. Installing while the folder has `.installing`.
Load loadFeeds(Fs& fs, const Str& dir, FeedsFile& out);
// Writes feeds.json into `dir`; with `dir` empty, creates /plugins/news
// first and sets `dir`. A news folder never stays without manifest.json.
// Refuses a list that isn't writable() and a folder being installed.
bool saveFeeds(Fs& fs, Str& dir, const FeedsFile& feeds);

// An item of a parsed feed that the index doesn't have.
struct NewItem {
  const FeedItem* item;
  Str key;
};

// A feed's news-index.json. Not copyable.
class FeedIndex {
 public:
  FeedIndex() : doc(jsonAllocator()) {}
  FeedIndex(const FeedIndex&) = delete;
  FeedIndex& operator=(const FeedIndex&) = delete;

  // An empty index for `feedUrl`; false when PSRAM runs out.
  bool reset(std::string_view feedUrl);
  // news-core.js parseIndex(); blank text is an empty index.
  Load parse(std::string_view text, std::string_view feedUrl);
  // JSON.stringify(index); false when PSRAM runs out.
  bool serialize(Str& out) const;
  // True once a change could not get memory: the index must not be written.
  bool overflowed() const { return doc.overflowed(); }

  bool has(std::string_view key) const;
  // newItems(): `items` not in the index, newest first.
  void newItems(const Vec<FeedItem>& items, Vec<NewItem>& out) const;
  // False when the entry could not be stored (no memory, or no slot): the
  // index is then overflowed() and must not be written.
  bool record(const FeedItem& item, std::string_view key, std::string_view file, std::string_view nowIso);
  bool recordSkipped(const FeedItem& item, std::string_view key, std::string_view nowIso);
  // makeRoom(): drops the oldest removed entries until `needed` more fit
  // within kMaxIndexEntries; returns how many fit (may be fewer).
  size_t makeRoom(size_t needed);
  // takenNames(): appends every file the index names to `names`.
  void takenNames(Vec<Str>& names) const;
  // applyKeeping(): files to delete (plain article names only). The entry
  // whose file is `spare` (case-folded) counts as kept this time.
  void applyKeeping(uint16_t keep, Vec<Str>& remove, std::string_view spare = {});
  // pruneIndex(): `items` is everything the feed lists now.
  void prune(const Vec<FeedItem>& items);
  // Titles of the articles on the card, newest first.
  void latestTitles(Vec<Str>& out) const;

  JsonObjectConst items() const { return doc["items"].as<JsonObjectConst>(); }
  // For the app's own changes (read and kept marks).
  JsonObject items() { return doc["items"].as<JsonObject>(); }
  // A feed's URL edited in the app: the folder's index names the new one.
  void setFeed(std::string_view feedUrl) { doc["feed"].set(feedUrl); }

 private:
  JsonDocument doc;
};

// Reads `<dir>/news-index.json`, or when it is missing the .part a cut
// write left, then the .bak a cut replace left. None: empty. One that exists
// but can't be read is Bad (more than the document's slots: NoMemory).
Load loadIndex(Fs& fs, const Str& dir, std::string_view feedUrl, FeedIndex& out);
bool saveIndex(Fs& fs, const Str& dir, const FeedIndex& index);

// refresh.lock (FORMAT.md "Refresh lock"): JSON for a lock taken at `nowMs`.
Str lockText(int64_t nowMs, std::string_view token);
// True when the lock file's text is another refresh's, under 10 minutes old
// and not dated in the future.
bool lockHeld(std::string_view text, int64_t nowMs, std::string_view token);
// plugin.js takeLock(): refuses a held lock, writes ours, reads it back.
bool takeLock(Fs& fs, const Str& pluginDir, int64_t nowMs, std::string_view token);
// Renewed at each feed (errors ignored), removed at the end.
void renewLock(Fs& fs, const Str& pluginDir, int64_t nowMs, std::string_view token);
void releaseLock(Fs& fs, const Str& pluginDir);

// app.json (FORMAT.md "App-only files"): the app's Refresh at sleep setting
// and its last refresh. The plugin never reads or writes it. Not copyable.
constexpr const char* kAppStateName = "app.json";
constexpr size_t kAppStateCap = 16 * 1024;
// Refresh at sleep: hours between refreshes, 0 for Off (news-reader D7).
constexpr uint8_t kSleepRefreshHours[] = {0, 1, 3, 6, 12, 24};
constexpr size_t kSleepRefreshChoices = sizeof(kSleepRefreshHours) / sizeof(kSleepRefreshHours[0]);

class AppState {
 public:
  AppState() : doc(jsonAllocator()) {}
  AppState(const AppState&) = delete;
  AppState& operator=(const AppState&) = delete;

  // Blank or unreadable text gives the defaults (the file is only ours, so
  // it may be written over); a newer format gives them too, not writable.
  Load parse(std::string_view text);
  bool writable() const { return canSave; }
  // Our fields replace theirs in place; unknown fields are kept.
  bool serialize(Str& out) const;

  uint8_t sleepHours = 0;     // one of kSleepRefreshHours
  int64_t lastRefreshMs = 0;  // wall clock; 0: never
  int64_t lastAttemptMs = 0;  // the last refresh at sleep that tried (joined Wi-Fi); 0: never

 private:
  JsonDocument doc;
  bool canSave = true;
};

// Reads `<dir>/app.json` (missing: defaults; a cut replace is recovered).
Load loadAppState(Fs& fs, const Str& dir, AppState& out);
// Refuses an empty `dir`, a folder being installed and a newer file.
bool saveAppState(Fs& fs, const Str& dir, const AppState& state);

// The status page (FORMAT.md "Status page"): status.json holds the last
// refresh's time and each feed's latest titles; README.md, made from it, is
// what stock firmware shows under Home > Plugins > News.
constexpr const char* kStatusName = "status.json";
constexpr const char* kReadmeName = "README.md";
constexpr size_t kStatusCap = 256 * 1024;
constexpr size_t kLatestTitles = 10;  // per feed, as plugin.js keeps them
// news-core.js statusReadme(): `lastRun` and `latest` are status.json's
// members (`latest` maps feed URLs to title arrays). False when PSRAM runs
// out.
bool statusReadme(const FeedsFile& feeds, JsonVariantConst lastRun, JsonVariantConst latest, Str& out);
// A feed's titles after a refresh.
struct FeedTitles {
  Str url;
  Vec<Str> titles;
};
// plugin.js saveStatus(): status.json with `lastRun` (when given) and the
// `fresh` titles replacing the old, titles of feeds no longer listed
// dropped, then README.md from it. Unknown members are kept. False when a
// file wasn't written (the page is a convenience: callers go on).
bool saveStatusPage(Fs& fs, const Str& pluginDir, const FeedsFile& feeds, const Str* lastRun,
                    const Vec<FeedTitles>& fresh);
// The last refresh's time as the status page shows it: "YYYY-MM-DD HH:MM"
// of `localMs` (wall-clock ms in the device's zone).
Str lastRunText(int64_t localMs);
// A zone's offset from UTC (ms) from one instant: `utcMs` and the local
// date (YYYYMMDD) and seconds of the day it shows there.
int64_t zoneOffsetMs(int64_t utcMs, uint32_t localDate, uint32_t localSeconds);
// Removes refresh.lock if `token` holds it (an abandoned refresh's own
// lock, which its worker can no longer remove); true if removed.
bool releaseOwnLock(Fs& fs, const Str& pluginDir, std::string_view token);

}  // namespace news
