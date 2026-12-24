#if !defined(ARDUINO) || CROSSPDA_NEWS

#include "NewsLibrary.h"

#include <algorithm>

namespace news {

namespace {

std::string_view view(const Str& s) { return std::string_view(s.data(), s.size()); }

// An entry with a file name: an article on the card. Only a name can be
// opened, so a file of another type doesn't count.
bool onCard(JsonVariantConst entry) { return entry["file"].is<JsonString>() && jsTruthy(entry["file"]); }

// The entry for `key` when it is an article on the card, else null.
JsonObject articleEntry(FeedIndex& index, std::string_view key) {
  JsonObject entry = index.items()[key].as<JsonObject>();
  return !entry.isNull() && onCard(entry) ? entry : JsonObject();
}

}  // namespace

void collectArticles(const FeedIndex& index, const uint8_t feed, Vec<ArticleRow>& out) {
  for (JsonPairConst kv : index.items()) {
    const JsonVariantConst entry = kv.value();
    if (!onCard(entry)) continue;
    // A title or date of another type reads as JavaScript's String() shows it.
    ArticleRow row;
    const std::string_view key = jsonView(kv.key());
    row.key.assign(key.data(), key.size());
    if (!entry["title"].isNull()) row.title = jsString(entry["title"]);
    if (jsTruthy(entry["date"])) row.date = jsString(entry["date"]);
    const std::string_view file = jsonView(entry["file"]);
    row.file.assign(file.data(), file.size());
    row.feed = feed;
    row.read = jsTruthy(entry["read"]);
    row.kept = jsTruthy(entry["kept"]);
    out.push_back(std::move(row));
  }
}

void sortArticles(Vec<ArticleRow>& rows) {
  std::sort(rows.begin(), rows.end(), [](const ArticleRow& a, const ArticleRow& b) {
    if (a.date != b.date) return view(b.date) < view(a.date);
    return view(a.key) < view(b.key);
  });
}

uint32_t unreadCount(const FeedIndex& index) {
  uint32_t count = 0;
  for (JsonPairConst kv : index.items()) {
    if (onCard(kv.value()) && !jsTruthy(kv.value()["read"])) count++;
  }
  return count;
}

bool setRead(FeedIndex& index, const std::string_view key, const bool read) {
  JsonObject entry = articleEntry(index, key);
  if (entry.isNull()) return false;
  entry["read"] = read;
  return true;
}

bool setKept(FeedIndex& index, const std::string_view key, const bool kept) {
  JsonObject entry = articleEntry(index, key);
  if (entry.isNull()) return false;
  entry["kept"] = kept;
  return true;
}

bool removeArticle(FeedIndex& index, const std::string_view key, Str& file) {
  file.clear();
  JsonObject entry = articleEntry(index, key);
  if (entry.isNull()) return false;
  const std::string_view name = jsonView(entry["file"].as<JsonVariantConst>());
  if (isArticleFile(name)) file.assign(name.data(), name.size());
  entry.remove("file");
  entry["removed"] = true;
  entry["kept"] = false;
  return true;
}

Str feedDir(const std::string_view folder) {
  Str dir(kNewsRoot);
  dir.push_back('/');
  dir.append(folder.data(), folder.size());
  return dir;
}

Str articlePath(const Str& dir, const std::string_view file) {
  Str path = dir;
  path.push_back('/');
  path.append(file.data(), file.size());
  return path;
}

bool removeFeedFiles(Fs& fs, const Str& dir) {
  Vec<Str> names;
  if (!fs.exists(dir.c_str())) return true;
  if (!fs.list(dir.c_str(), names)) return false;
  bool ok = true;
  size_t left = 0;
  const Str index(kIndexName);
  const Str part = index + ".part";
  for (const Str& name : names) {
    if (isArticleFile(view(name))) {
      ok = fs.removeArticle(articlePath(dir, view(name)).c_str()) && ok;
    } else if (name == index || name == part) {
      ok = fs.remove(articlePath(dir, view(name)).c_str()) && ok;
    } else {
      left++;  // the user's own files stay, and so does the folder
    }
  }
  if (ok && left == 0) fs.rmdir(dir.c_str());
  return ok;
}

}  // namespace news

#endif
