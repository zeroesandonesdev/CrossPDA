#if !defined(ARDUINO) || CROSSPDA_NEWS

#include "NewsStore.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "NewsMarkup.h"

namespace news {

namespace {

constexpr const char* kManifest =
    "{\"name\":\"news\",\"title\":\"News\",\"description\":\"Your feeds, saved as books in "
    "/News.\",\"version\":\"0.0.0\"}\n";

bool startsWithNoCase(std::string_view s, std::string_view prefix) {
  if (s.size() < prefix.size()) return false;
  for (size_t i = 0; i < prefix.size(); i++) {
    char c = s[i];
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (c != prefix[i]) return false;
  }
  return true;
}

bool endsWithNoCase(std::string_view s, std::string_view suffix) {
  return s.size() >= suffix.size() && startsWithNoCase(s.substr(s.size() - suffix.size()), suffix);
}

std::string_view view(const Str& s) { return std::string_view(s.data(), s.size()); }

Str join(const Str& dir, std::string_view name) {
  Str path = dir;
  path.push_back('/');
  path.append(name.data(), name.size());
  return path;
}

// clean(String(v || '')).
Str cleanJs(JsonVariantConst v) {
  if (!jsTruthy(v)) return Str();
  if (v.is<JsonString>()) return clean(jsonView(v));
  return clean(view(jsString(v)));
}

// news-core.js parse format check: a number no newer than ours.
bool formatKnown(JsonVariantConst v) { return v["format"].is<double>() && !(v["format"].as<double>() > kFormat); }

Load parseJson(std::string_view text, JsonDocument& doc) {
  text = withoutBom(text);
  if (!strictJson(text)) return Load::Bad;
  const DeserializationError err =
      deserializeJson(doc, text.data(), text.size(), DeserializationOption::NestingLimit(kJsonNesting));
  if (err == DeserializationError::NoMemory) return Load::NoMemory;
  if (err || doc.isNull()) return Load::Bad;  // JSON null: news-core.js throws a TypeError
  if (!formatKnown(doc.as<JsonVariantConst>())) return Load::Newer;
  return Load::Ok;
}

// A member of an object being written: a parsed value, or one of ours.
struct Member {
  std::string_view key;
  JsonVariantConst value;
  int8_t ours;  // -1: `value`
};

// Object.assign({}, base, ours): base's members, ours replacing those of the
// same name in place and the rest added in order.
void mergeMembers(JsonVariantConst base, const char* const* names, size_t count, Vec<Member>& out) {
  out.clear();
  if (base.is<JsonObjectConst>()) {
    for (JsonPairConst kv : base.as<JsonObjectConst>()) {
      const std::string_view k = jsonView(kv.key());
      int8_t ours = -1;
      for (size_t i = 0; i < count; i++) {
        if (k == names[i]) ours = static_cast<int8_t>(i);
      }
      out.push_back({k, kv.value(), ours});
    }
  }
  for (size_t i = 0; i < count; i++) {
    bool present = false;
    for (const Member& m : out) present = present || m.ours == static_cast<int8_t>(i);
    if (!present) out.push_back({names[i], JsonVariantConst(), static_cast<int8_t>(i)});
  }
}

template <typename WriteOurs>
void writeMembers(JsonWriter& w, const Vec<Member>& members, int depth, WriteOurs writeOurs) {
  Vec<uint32_t> order;
  jsKeyOrder(members.size(), [&](size_t i) { return members[i].key; }, order);
  w.beginObject();
  for (size_t i = 0; i < order.size(); i++) {
    const Member& m = members[order[i]];
    w.key(m.key, i == 0, depth);
    if (m.ours < 0) {
      w.value(m.value, depth + 1);
    } else {
      writeOurs(m.ours);
    }
  }
  w.endObject(members.empty(), depth);
}

// Newest first, equal dates by key (news-core.js byDateDesc).
struct Dated {
  std::string_view key;
  Str date;
};
void sortNewestFirst(Vec<Dated>& v) {
  std::sort(v.begin(), v.end(), [](const Dated& a, const Dated& b) {
    if (view(a.date) != view(b.date)) return jsLess(view(b.date), view(a.date));
    return jsLess(a.key, b.key);
  });
}

Str dateOf(JsonVariantConst entry) { return jsTruthy(entry["date"]) ? jsString(entry["date"]) : Str(); }

// JavaScript's Number(v) as far as a lock's time needs: NaN for anything
// that can't be a time.
double jsNumber(JsonVariantConst v) {
  if (v.is<bool>()) return v.as<bool>() ? 1 : 0;
  if (v.is<double>()) return v.as<double>();
  if (v.is<JsonString>()) {
    const std::string_view t = jsTrim(jsonView(v));
    if (t.empty()) return 0;
    const Str s(t.data(), t.size());
    char* end = nullptr;
    const double d = std::strtod(s.c_str(), &end);
    return end == s.c_str() + s.size() ? d : NAN;
  }
  if (v.isNull() && !v.isUnbound()) return 0;
  return NAN;
}

}  // namespace

bool writeWhole(Fs& fs, const Str& path, std::string_view data) {
  Str part = path;
  part.append(".part");
  if (!fs.create(part.c_str())) return false;
  bool ok = fs.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
  ok = fs.close() && ok;
  if (!ok) {
    fs.remove(part.c_str());
    return false;
  }
  // A failed move may leave only the part: readers look for it.
  return fs.replace(part.c_str(), path.c_str());
}

Str normalizeUrl(std::string_view url) {
  const Str s = clean(url);
  const std::string_view v = view(s);
  size_t schemeLen = 0;
  if (startsWithNoCase(v, "https://")) {
    schemeLen = 5;
  } else if (startsWithNoCase(v, "http://")) {
    schemeLen = 4;
  } else {
    return s;
  }
  const size_t hostStart = schemeLen + 3;
  size_t hostEnd = v.find_first_of("/?#", hostStart);
  if (hostEnd == std::string_view::npos) hostEnd = v.size();
  if (hostEnd == hostStart) return s;
  const std::string_view rest = v.substr(hostEnd);
  // The regex's `.` doesn't match U+2028 or U+2029 (CR and LF are already
  // collapsed): no match, the URL stays as it is.
  if (rest.find("\xe2\x80\xa8") != std::string_view::npos || rest.find("\xe2\x80\xa9") != std::string_view::npos) {
    return s;
  }
  Str out = fold(v.substr(0, schemeLen));
  out.append("://");
  out.append(fold(v.substr(hostStart, hostEnd - hostStart)));
  out.append(rest.data(), rest.size());
  return out;
}

bool isHttpUrl(std::string_view url) { return startsWithNoCase(url, "http://") || startsWithNoCase(url, "https://"); }

bool isArticleFile(std::string_view name) {
  if (!endsWithNoCase(name, ".epub") || name.find_first_of("/\\") != std::string_view::npos ||
      name.find("..") != std::string_view::npos || name[0] == '.') {
    return false;
  }
  for (char c : name) {
    if (static_cast<uint8_t>(c) < 0x20 || c == 0x7f) return false;
  }
  return true;
}

// --- feeds.json ---------------------------------------------------------------

Load FeedsFile::parse(std::string_view text) {
  feeds.clear();
  ignored.clear();
  keep = kDefaultKeep;
  doc.clear();
  canSave = true;
  if (clean(withoutBom(text)).empty()) return Load::Ok;
  const Load load = parseJson(text, doc);
  if (load != Load::Ok) {
    doc.clear();
    canSave = false;
    return load;
  }
  const JsonVariantConst root = doc.as<JsonVariantConst>();
  const JsonVariantConst k = root["keep"];
  if (k.is<double>()) {
    const double d = k.as<double>();
    if (d == 10 || d == 25 || d == 50 || d == 100 || d == 0) keep = static_cast<uint16_t>(d);
  }
  if (root["feeds"].is<JsonArrayConst>()) {
    for (JsonVariantConst f : root["feeds"].as<JsonArrayConst>()) {
      const JsonVariantConst url = f["url"];
      const bool valid = url.is<JsonString>() && isHttpUrl(view(clean(jsonView(url))));
      if (!valid || feeds.size() >= kMaxFeeds) {
        ignored.push_back(f);
        continue;
      }
      FeedEntry e;
      e.url = clean(jsonView(url));
      e.name = cleanJs(f["name"]);
      if (e.name.empty()) e.name = e.url;
      const std::string_view user = jsonView(f["user"]);
      const std::string_view password = jsonView(f["password"]);
      e.user.assign(user.data(), user.size());
      e.password.assign(password.data(), password.size());
      e.fullText = jsTruthy(f["fullText"]);
      const std::string_view folder = jsonView(f["folder"]);
      if (f["folder"].is<JsonString>() && folder == view(safeName(folder)))
        e.folder.assign(folder.data(), folder.size());
      e.extra = f;
      feeds.push_back(std::move(e));
    }
  }
  // Feeds without a folder, or with one an earlier feed has, get one now.
  for (size_t i = 0; i < feeds.size(); i++) {
    FeedEntry& f = feeds[i];
    bool taken = false;
    for (size_t j = 0; j < i && !f.folder.empty(); j++) {
      taken = taken || (!feeds[j].folder.empty() && fold(view(feeds[j].folder)) == fold(view(f.folder)));
    }
    if (f.folder.empty() || taken) {
      f.folder.clear();
      f.folder = freeFolder(view(f.name), &f);
    }
  }
  if (doc.overflowed()) {
    feeds.clear();
    ignored.clear();
    doc.clear();
    canSave = false;
    return Load::NoMemory;
  }
  return Load::Ok;
}

Str FeedsFile::freeFolder(std::string_view name, const FeedEntry* except) const {
  for (unsigned k = 1;; k++) {
    char suffix[16] = "";
    if (k > 1) std::snprintf(suffix, sizeof(suffix), " (%u)", k);
    Str folder = safeName(name, kFolderMaxBytes - std::strlen(suffix));
    folder.append(suffix);
    const Str folded = fold(view(folder));
    bool used = false;
    for (const FeedEntry& f : feeds) used = used || (&f != except && fold(view(f.folder)) == folded);
    if (!used) return folder;
  }
}

bool FeedsFile::add(std::string_view name, std::string_view url, std::string_view user, std::string_view password,
                    bool fullText) {
  if (feeds.size() >= kMaxFeeds) return false;
  FeedEntry e;
  e.url = clean(url);
  if (!isHttpUrl(view(e.url))) return false;
  const Str normal = normalizeUrl(view(e.url));
  for (const FeedEntry& f : feeds) {
    if (normalizeUrl(view(f.url)) == normal) return false;
  }
  e.name = clean(name);
  if (e.name.empty()) e.name = e.url;
  e.user.assign(user.data(), user.size());
  e.password.assign(password.data(), password.size());
  e.fullText = fullText;
  e.folder = freeFolder(view(e.name));
  feeds.push_back(std::move(e));
  return true;
}

bool FeedsFile::serialize(Str& out) const {
  static const char* const rootNames[] = {"format", "keep", "feeds"};
  static const char* const feedNames[] = {"name", "url", "user", "password", "fullText", "folder"};
  Vec<Member> root;
  mergeMembers(doc.as<JsonVariantConst>(), rootNames, 3, root);
  Vec<Vec<Member>> perFeed(feeds.size());
  for (size_t i = 0; i < feeds.size(); i++) mergeMembers(feeds[i].extra, feedNames, 6, perFeed[i]);
  const bool ok = writeJson(out, true, [&](JsonWriter& w) {
    writeMembers(w, root, 0, [&](int8_t which) {
      if (which == 0) {
        w.number(kFormat);
      } else if (which == 1) {
        w.number(keep);
      } else {
        w.beginArray();
        size_t n = 0;
        for (size_t i = 0; i < feeds.size(); i++, n++) {
          const FeedEntry& f = feeds[i];
          w.element(n == 0, 1);
          writeMembers(w, perFeed[i], 2, [&](int8_t field) {
            switch (field) {
              case 0:
                w.string(view(f.name));
                break;
              case 1:
                w.string(view(f.url));
                break;
              case 2:
                w.string(view(f.user));
                break;
              case 3:
                w.string(view(f.password));
                break;
              case 4:
                w.boolean(f.fullText);
                break;
              default:
                w.string(view(f.folder));
            }
          });
        }
        for (const JsonVariantConst& v : ignored) {
          w.element(n == 0, 1);
          w.value(v, 2);
          n++;
        }
        w.endArray(n == 0, 1);
      }
    });
  });
  if (!ok || !tryReserve(out, out.size() + 1)) return false;
  out.push_back('\n');
  return true;
}

// --- OPML ---------------------------------------------------------------------

Result parseOpml(std::string_view text, Vec<OpmlFeed>& out) {
  out.clear();
  if (text.substr(0, 3) == "\xef\xbb\xbf") text.remove_prefix(3);
  Markup m;
  if (m.parse(text, false) == Result::NoMemory) return Result::NoMemory;
  // Elements in document order (news-core.js findAll).
  Vec<NodeId> after;
  NodeId c = m.firstChild(m.root());
  while (true) {
    if (c == kNoNode) {
      if (after.empty()) break;
      c = after.back();
      after.pop_back();
      continue;
    }
    if (m.isText(c)) {
      c = m.nextSibling(c);
      continue;
    }
    if (localName(m.name(c)) == "outline") {
      Str url = clean(m.attrOr(c, "xmlurl"));
      if (!url.empty()) {
        std::string_view name = m.attrOr(c, "text");
        if (name.empty()) name = m.attrOr(c, "title");
        OpmlFeed feed{clean(name), std::move(url)};
        if (feed.name.empty()) feed.name = feed.url;
        out.push_back(std::move(feed));
      }
    }
    after.push_back(m.nextSibling(c));
    c = m.firstChild(c);
  }
  return Result::Ok;
}

size_t importOpml(FeedsFile& feeds, const Vec<OpmlFeed>& found) {
  size_t added = 0;
  for (const OpmlFeed& f : found) added += feeds.add(view(f.name), view(f.url)) ? 1 : 0;
  return added;
}

// --- where the feed file lives ----------------------------------------------------

Str findPluginDir(Fs& fs) {
  for (const char* root : kPluginRoots) {
    Str dir(root);
    dir.append("/news");
    if (fs.exists(dir.c_str())) return dir;
  }
  return Str();
}

namespace {

bool installing(Fs& fs, const Str& dir) { return !dir.empty() && fs.exists(join(dir, ".installing").c_str()); }

// Reads `path`, or when it is missing the first of its `fallbacks` (cut
// writes and replaces) that parses. `parse(text)` gives the Load.
template <typename Parse>
Load readRecovered(Fs& fs, const Str& path, size_t cap, std::initializer_list<const char*> fallbacks, Parse parse) {
  Str text;
  if (fs.exists(path.c_str())) {
    const Result r = fs.read(path.c_str(), cap, text);
    if (r == Result::NoMemory) return Load::NoMemory;
    if (r != Result::Ok) return Load::Bad;
    return parse(view(text));
  }
  for (const char* suffix : fallbacks) {
    Str other = path;
    other.append(suffix);
    if (!fs.exists(other.c_str())) continue;
    const Result r = fs.read(other.c_str(), cap, text);
    if (r == Result::NoMemory) return Load::NoMemory;
    if (r != Result::Ok) continue;
    const Load load = parse(view(text));
    if (load != Load::Bad) return load;  // a cut copy is skipped
  }
  return parse("");
}

}  // namespace

Load loadFeeds(Fs& fs, const Str& dir, FeedsFile& out) {
  if (dir.empty()) return out.parse("");
  if (installing(fs, dir)) {
    out.parse("{");  // empty and not writable
    return Load::Installing;
  }
  return readRecovered(fs, join(dir, kFeedsName), kFeedsFileCap, {".bak", ".part"},
                       [&](std::string_view text) { return out.parse(text); });
}

bool saveFeeds(Fs& fs, Str& dir, const FeedsFile& feeds) {
  if (!feeds.writable() || installing(fs, dir)) return false;
  Str text;
  if (!feeds.serialize(text)) return false;
  bool created = false;
  if (dir.empty()) {
    if (!fs.mkdir("/plugins") || !fs.mkdir("/plugins/news")) return false;
    dir = "/plugins/news";
    created = true;
  }
  const Str manifest = join(dir, "manifest.json");
  if (!fs.exists(manifest.c_str()) && !writeWhole(fs, manifest, kManifest)) {
    if (created) {
      fs.rmdir(dir.c_str());
      dir.clear();
    }
    return false;
  }
  return writeWhole(fs, join(dir, kFeedsName), view(text));
}

// --- per-feed index ---------------------------------------------------------------

bool FeedIndex::reset(std::string_view feedUrl) {
  doc.clear();
  doc["format"] = kFormat;
  doc["feed"].set(feedUrl);
  doc["items"].to<JsonObject>();
  return !doc.overflowed();
}

Load FeedIndex::parse(std::string_view text, std::string_view feedUrl) {
  doc.clear();
  if (clean(withoutBom(text)).empty()) return reset(feedUrl) ? Load::Ok : Load::NoMemory;
  const Load load = parseJson(text, doc);
  if (load != Load::Ok) {
    doc.clear();
    return load;
  }
  const JsonVariantConst feed = doc.as<JsonVariantConst>()["feed"];
  const bool named = jsTruthy(feed);
  if (named && normalizeUrl(view(jsString(feed))) != normalizeUrl(feedUrl)) {
    doc.clear();
    return Load::OtherFeed;
  }
  // Entries that aren't objects are dropped.
  if (doc["items"].is<JsonObject>()) {
    JsonObject items = doc["items"].as<JsonObject>();
    for (JsonObject::iterator it = items.begin(); it != items.end();) {
      JsonObject::iterator next = it;
      ++next;
      if (!it->value().is<JsonObject>()) items.remove(it);
      it = next;
    }
  } else {
    doc["items"].to<JsonObject>();
  }
  if (!named) doc["feed"].set(feedUrl);
  if (doc.overflowed()) {
    doc.clear();
    return Load::NoMemory;
  }
  return Load::Ok;
}

bool FeedIndex::serialize(Str& out) const {
  return writeJson(out, false, [&](JsonWriter& w) { w.value(doc.as<JsonVariantConst>(), 0); });
}

bool FeedIndex::has(std::string_view key) const { return !items()[key].isNull(); }

void FeedIndex::newItems(const Vec<FeedItem>& list, Vec<NewItem>& out) const {
  out.clear();
  for (const FeedItem& item : list) {
    Str key = itemKey(item);
    if (has(view(key))) continue;
    bool seen = false;
    for (const NewItem& n : out) seen = seen || n.key == key;
    if (!seen) out.push_back({&item, std::move(key)});
  }
  std::sort(out.begin(), out.end(), [](const NewItem& a, const NewItem& b) {
    if (a.item->date != b.item->date) return jsLess(view(b.item->date), view(a.item->date));
    return jsLess(view(a.key), view(b.key));
  });
}

bool FeedIndex::record(const FeedItem& item, std::string_view key, std::string_view file, std::string_view nowIso) {
  JsonObject e = items()[key].to<JsonObject>();
  e["file"].set(file);
  e["title"].set(view(item.title));
  e["date"].set(item.date.empty() ? nowIso : view(item.date));
  e["link"].set(view(item.link));
  e["read"] = false;
  e["kept"] = false;
  e["added"].set(nowIso);
  return !doc.overflowed();
}

bool FeedIndex::recordSkipped(const FeedItem& item, std::string_view key, std::string_view nowIso) {
  JsonObject e = items()[key].to<JsonObject>();
  e["title"].set(view(item.title));
  e["date"].set(item.date.empty() ? nowIso : view(item.date));
  e["link"].set(view(item.link));
  e["read"] = false;
  e["kept"] = false;
  e["added"].set(nowIso);
  e["removed"] = true;
  return !doc.overflowed();
}

void FeedIndex::applyKeeping(uint16_t keep, Vec<Str>& remove, const std::string_view spare) {
  remove.clear();
  if (keep == 0) return;
  const Str spared = fold(spare);
  Vec<Dated> onCard;
  for (JsonPair kv : items()) {
    const JsonVariantConst v = kv.value();
    if (!jsTruthy(v["file"]) || jsTruthy(v["kept"])) continue;
    if (!spared.empty() && v["file"].is<JsonString>() && fold(jsonView(v["file"])) == spared) continue;
    onCard.push_back({jsonView(kv.key()), dateOf(v)});
  }
  sortNewestFirst(onCard);
  Vec<Str> goneFiles;  // copied: removing the member frees it
  for (size_t i = keep; i < onCard.size(); i++) {
    JsonObject e = items()[onCard[i].key].as<JsonObject>();
    const JsonVariantConst file = e["file"];
    const std::string_view name = file.is<JsonString>() ? jsonView(file) : std::string_view();
    goneFiles.push_back(name.empty() ? Str() : Str(name.data(), name.size()));
    e["removed"] = true;
    e["kept"] = false;
    e.remove("file");
  }
  // A file another entry still names stays (case-folded, as FAT compares).
  Vec<Str> named;
  takenNames(named);
  for (Str& n : named) n = fold(view(n));
  std::sort(named.begin(), named.end());
  for (const Str& file : goneFiles) {
    if (file.empty() || !isArticleFile(view(file))) continue;
    Str folded = fold(view(file));
    const auto at = std::lower_bound(named.begin(), named.end(), folded);
    if (at != named.end() && *at == folded) continue;
    named.insert(at, std::move(folded));  // once
    remove.push_back(file);
  }
}

size_t FeedIndex::makeRoom(size_t needed) {
  size_t count = items().size();
  if (count + needed <= kMaxIndexEntries) return needed;
  Vec<Dated> removed;
  for (JsonPair kv : items()) {
    const JsonVariantConst v = kv.value();
    if (jsTruthy(v["removed"])) removed.push_back({jsonView(kv.key()), dateOf(v)});
  }
  sortNewestFirst(removed);
  Vec<Str> drop;  // keys copied: removing frees them
  while (count + needed > kMaxIndexEntries && !removed.empty()) {
    drop.emplace_back(removed.back().key.data(), removed.back().key.size());
    removed.pop_back();
    count--;
  }
  for (const Str& key : drop) items().remove(view(key));
  return count >= kMaxIndexEntries ? 0 : std::min(needed, kMaxIndexEntries - count);
}

void FeedIndex::takenNames(Vec<Str>& names) const {
  for (JsonPairConst kv : items()) {
    const JsonVariantConst file = kv.value()["file"];
    if (file.is<JsonString>()) {
      const std::string_view f = jsonView(file);
      names.emplace_back(f.data(), f.size());
    }
  }
}

void FeedIndex::prune(const Vec<FeedItem>& list) {
  Vec<Str> live;
  live.reserve(list.size());
  for (const FeedItem& item : list) live.push_back(itemKey(item));
  std::sort(live.begin(), live.end());
  JsonObject all = items();
  Vec<Dated> removed;
  for (JsonObject::iterator it = all.begin(); it != all.end();) {
    JsonObject::iterator next = it;
    ++next;
    const JsonVariantConst v = it->value();
    if (jsTruthy(v["removed"])) {
      const std::string_view key = jsonView(it->key());
      if (!std::binary_search(live.begin(), live.end(), Str(key.data(), key.size()))) {
        all.remove(it);
      } else {
        removed.push_back({key, dateOf(v)});
      }
    }
    it = next;
  }
  if (removed.size() <= kMaxRemovedEntries) return;
  sortNewestFirst(removed);
  // Keys of the oldest, copied: removing frees them.
  Vec<Str> drop;
  for (size_t i = kMaxRemovedEntries; i < removed.size(); i++)
    drop.emplace_back(removed[i].key.data(), removed[i].key.size());
  for (const Str& key : drop) all.remove(view(key));
}

void FeedIndex::latestTitles(Vec<Str>& out) const {
  Vec<Dated> onCard;
  for (JsonPairConst kv : items()) {
    if (jsTruthy(kv.value()["file"])) onCard.push_back({jsonView(kv.key()), dateOf(kv.value())});
  }
  sortNewestFirst(onCard);
  out.clear();
  for (const Dated& d : onCard) {
    const JsonVariantConst title = items()[d.key]["title"];
    if (title.is<JsonString>()) {
      const std::string_view t = jsonView(title);
      out.emplace_back(t.data(), t.size());
    } else {
      out.push_back(title.isNull() ? Str() : jsString(title));
    }
  }
}

Load loadIndex(Fs& fs, const Str& dir, std::string_view feedUrl, FeedIndex& out) {
  return readRecovered(fs, join(dir, kIndexName), kIndexCap, {".part", ".bak"},
                       [&](std::string_view text) { return out.parse(text, feedUrl); });
}

bool saveIndex(Fs& fs, const Str& dir, const FeedIndex& index) {
  if (index.overflowed()) return false;
  Str text;
  return index.serialize(text) && writeWhole(fs, join(dir, kIndexName), view(text));
}

// --- refresh lock -----------------------------------------------------------------

Str lockText(int64_t nowMs, std::string_view token) {
  Str out;
  writeJson(out, false, [&](JsonWriter& w) {
    w.beginObject();
    w.key("started", true, 0);
    w.number(static_cast<double>(nowMs));
    w.key("token", false, 0);
    w.string(token);
    w.endObject(false, 0);
  });
  return out;
}

bool lockHeld(std::string_view text, int64_t nowMs, std::string_view token) {
  if (clean(text).empty() || !strictJson(text)) return false;  // JSON.parse throws: no lock
  JsonDocument doc(jsonAllocator());
  if (deserializeJson(doc, text.data(), text.size(), DeserializationOption::NestingLimit(kJsonNesting))) return false;
  const JsonVariantConst lock = doc.as<JsonVariantConst>();
  if (!lock.is<JsonObjectConst>()) return false;  // no "started": NaN
  const JsonVariantConst held = lock["token"];
  if (held.is<JsonString>() && jsonView(held) == token) return false;
  const double age = static_cast<double>(nowMs) - jsNumber(lock["started"]);
  return age >= 0 && age < static_cast<double>(kLockStaleMs);
}

bool takeLock(Fs& fs, const Str& pluginDir, int64_t nowMs, std::string_view token) {
  const Str path = join(pluginDir, kLockName);
  Str text;
  if (fs.exists(path.c_str())) {
    const Result r = fs.read(path.c_str(), 4096, text);
    if (r == Result::NoMemory) return false;
    if (r == Result::Ok && lockHeld(view(text), nowMs, token)) return false;
  }
  if (!writeWhole(fs, path, view(lockText(nowMs, token)))) return false;
  // Read back: another refresh that wrote at the same moment wins.
  text.clear();
  if (fs.read(path.c_str(), 4096, text) != Result::Ok) return false;
  JsonDocument doc(jsonAllocator());
  if (deserializeJson(doc, text.data(), text.size())) return false;
  const JsonVariantConst mine = doc.as<JsonVariantConst>()["token"];
  return mine.is<JsonString>() && jsonView(mine) == token;
}

void renewLock(Fs& fs, const Str& pluginDir, int64_t nowMs, std::string_view token) {
  writeWhole(fs, join(pluginDir, kLockName), view(lockText(nowMs, token)));
}

void releaseLock(Fs& fs, const Str& pluginDir) { fs.remove(join(pluginDir, kLockName).c_str()); }

// --- app.json -----------------------------------------------------------------

Load AppState::parse(std::string_view text) {
  sleepHours = 0;
  lastRefreshMs = 0;
  lastAttemptMs = 0;
  doc.clear();
  canSave = true;
  if (clean(withoutBom(text)).empty()) return Load::Ok;
  const Load load = parseJson(text, doc);
  if (load != Load::Ok || !doc.is<JsonObject>()) {
    doc.clear();
    canSave = load != Load::Newer;
    return load == Load::Ok ? Load::Bad : load;
  }
  const JsonVariantConst root = doc.as<JsonVariantConst>();
  const double hours = jsNumber(root["sleepRefreshHours"]);
  for (const uint8_t h : kSleepRefreshHours) {
    if (hours == h) sleepHours = h;
  }
  const double last = jsNumber(root["lastRefresh"]);
  if (std::isfinite(last) && last > 0 && last < 9e15) lastRefreshMs = static_cast<int64_t>(last);
  const double tried = jsNumber(root["lastAttempt"]);
  if (std::isfinite(tried) && tried > 0 && tried < 9e15) lastAttemptMs = static_cast<int64_t>(tried);
  return Load::Ok;
}

bool AppState::serialize(Str& out) const {
  static const char* const names[] = {"format", "sleepRefreshHours", "lastRefresh", "lastAttempt"};
  Vec<Member> root;
  mergeMembers(doc.as<JsonVariantConst>(), names, 4, root);
  const bool ok = writeJson(out, true, [&](JsonWriter& w) {
    writeMembers(w, root, 0, [&](int8_t which) {
      if (which == 0) {
        w.number(kFormat);
      } else if (which == 1) {
        w.number(sleepHours);
      } else if (which == 2) {
        w.number(static_cast<double>(lastRefreshMs));
      } else {
        w.number(static_cast<double>(lastAttemptMs));
      }
    });
  });
  if (!ok || !tryReserve(out, out.size() + 1)) return false;
  out.push_back('\n');
  return true;
}

Load loadAppState(Fs& fs, const Str& dir, AppState& out) {
  if (dir.empty()) return out.parse("");
  if (installing(fs, dir)) {
    out.parse("");
    return Load::Installing;
  }
  return readRecovered(fs, join(dir, kAppStateName), kAppStateCap, {".bak", ".part"},
                       [&](std::string_view text) { return out.parse(text); });
}

bool saveAppState(Fs& fs, const Str& dir, const AppState& state) {
  if (dir.empty() || !state.writable() || installing(fs, dir)) return false;
  Str text;
  return state.serialize(text) && writeWhole(fs, join(dir, kAppStateName), view(text));
}

namespace {

constexpr size_t kReadmeMaxBytes = 15 * 1024;

// The README's lines, put through `put` (counted first, then written).
template <typename Put>
void readmeText(const FeedsFile& feeds, JsonVariantConst lastRun, JsonVariantConst latest, Put put) {
  put("# News\n\nArticles are in the Library, folder /News, one folder per feed.\n"
      "Refresh and feed editing: open the device's web page (File transfer), then Plugins > News.\n");
  if (jsTruthy(lastRun)) {
    put("\nLast refresh: ");
    if (lastRun.is<JsonString>()) {
      put(jsonView(lastRun));
    } else {
      const Str s = jsString(lastRun);
      put(view(s));
    }
    put("\n");
  }
  if (feeds.feeds.empty()) put("\nNo feeds yet. Add them on the web page.");
  for (const FeedEntry& f : feeds.feeds) {
    put("\n## ");
    put(view(f.name));
    const JsonArrayConst titles = latest[view(f.url)].as<JsonArrayConst>();
    if (titles.size() == 0) put("\n(no articles yet)");
    size_t n = 0;
    for (JsonVariantConst t : titles) {
      if (n++ == kLatestTitles) break;
      put("\n- ");
      if (t.is<JsonString>()) {
        put(jsonView(t));
      } else {
        const Str s = jsString(t);
        put(view(s));
      }
    }
    put("\n");
  }
}

}  // namespace

bool statusReadme(const FeedsFile& feeds, JsonVariantConst lastRun, JsonVariantConst latest, Str& out) {
  // lines.join('\n'): a trailing empty line adds no newline after it, so the
  // text is built with each line's newline before it (the header's last
  // line is the blank one).
  size_t size = 0;
  readmeText(feeds, lastRun, latest, [&](std::string_view s) { size += s.size(); });
  out.clear();
  if (!tryReserve(out, size)) return false;
  readmeText(feeds, lastRun, latest, [&](std::string_view s) { out.append(s.data(), s.size()); });
  if (out.size() > kReadmeMaxBytes) {
    Str cut = utf8Cut(view(out), kReadmeMaxBytes);
    out.swap(cut);
    if (!tryReserve(out, out.size() + 4)) return false;
    out.append("\n...");
  }
  return true;
}

bool saveStatusPage(Fs& fs, const Str& pluginDir, const FeedsFile& feeds, const Str* lastRun,
                    const Vec<FeedTitles>& fresh) {
  if (pluginDir.empty() || installing(fs, pluginDir)) return false;
  JsonDocument old(jsonAllocator());
  // As plugin.js reads it: anything but a JSON object gives the defaults.
  const Load load =
      readRecovered(fs, join(pluginDir, kStatusName), kStatusCap, {".bak", ".part"}, [&](std::string_view text) {
        old.clear();
        text = withoutBom(text);
        if (clean(text).empty()) return Load::Ok;
        if (!strictJson(text)) return Load::Bad;
        const DeserializationError err =
            deserializeJson(old, text.data(), text.size(), DeserializationOption::NestingLimit(kJsonNesting));
        if (err == DeserializationError::NoMemory) return Load::NoMemory;
        if (err || !old.is<JsonObject>()) {
          old.clear();
          return Load::Bad;
        }
        return Load::Ok;
      });
  if (load == Load::NoMemory) return false;
  // Object.assign({lastRun: '', latest: {}}, file), latest reset unless an
  // object: those two first, then the file's other members in order.
  const JsonObjectConst from = old.as<JsonObjectConst>();
  JsonDocument doc(jsonAllocator());
  if (lastRun != nullptr) {
    doc["lastRun"].set(view(*lastRun));
  } else if (from["lastRun"].isUnbound()) {
    doc["lastRun"].set("");
  } else {
    doc["lastRun"].set(from["lastRun"]);
  }
  JsonObject latest = doc["latest"].to<JsonObject>();
  if (from["latest"].is<JsonObjectConst>()) latest.set(from["latest"].as<JsonObjectConst>());
  for (JsonPairConst kv : from) {
    const std::string_view key = jsonView(kv.key());
    if (key != "lastRun" && key != "latest") doc[key].set(kv.value());
  }
  for (const FeedTitles& f : fresh) {
    JsonArray titles = latest[view(f.url)].to<JsonArray>();
    for (const Str& t : f.titles) titles.add(view(t));
  }
  // Titles of feeds no longer listed go (keys copied: removing frees them).
  Vec<Str> gone;
  for (JsonPair kv : latest) {
    const std::string_view url = jsonView(kv.key());
    const bool listed =
        std::any_of(feeds.feeds.begin(), feeds.feeds.end(), [&](const FeedEntry& e) { return view(e.url) == url; });
    if (!listed) gone.emplace_back(url.data(), url.size());
  }
  for (const Str& url : gone) latest.remove(view(url));
  if (doc.overflowed()) return false;
  Str text;
  if (!writeJson(text, false, [&](JsonWriter& w) { w.value(doc.as<JsonVariantConst>(), 0); })) return false;
  bool ok = writeWhole(fs, join(pluginDir, kStatusName), view(text));
  const JsonVariantConst root = doc.as<JsonVariantConst>();
  if (!statusReadme(feeds, root["lastRun"], root["latest"], text)) return false;
  return writeWhole(fs, join(pluginDir, kReadmeName), view(text)) && ok;
}

int64_t zoneOffsetMs(const int64_t utcMs, const uint32_t localDate, const uint32_t localSeconds) {
  // Days since 1970 of the local date (Howard Hinnant's days_from_civil).
  int64_t y = localDate / 10000;
  const int64_t m = localDate / 100 % 100;
  const int64_t d = localDate % 100;
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const int64_t days = era * 146097 + doe - 719468;
  const int64_t localMs = days * 86400000LL + static_cast<int64_t>(localSeconds) * 1000;
  const int64_t wholeSecond = utcMs - ((utcMs % 1000) + 1000) % 1000;
  return localMs - wholeSecond;
}

bool releaseOwnLock(Fs& fs, const Str& pluginDir, const std::string_view token) {
  if (pluginDir.empty() || token.empty()) return false;
  const Str path = join(pluginDir, kLockName);
  Str text;
  if (fs.read(path.c_str(), 4096, text) != Result::Ok) return false;
  JsonDocument doc(jsonAllocator());
  if (!strictJson(view(text)) || deserializeJson(doc, text.data(), text.size())) return false;
  const JsonVariantConst held = doc["token"];
  if (!held.is<JsonString>() || jsonView(held) != token) return false;
  return fs.remove(path.c_str());
}

Str lastRunText(const int64_t localMs) {
  // isoFromMs(): "YYYY-MM-DDTHH:MM:SS.sssZ".
  Str iso = isoFromMs(localMs);
  if (iso.size() < 16) return iso;
  iso[10] = ' ';
  iso.resize(16);
  return iso;
}

}  // namespace news

#endif
