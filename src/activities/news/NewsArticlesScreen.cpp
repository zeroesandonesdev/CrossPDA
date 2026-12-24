#if CROSSPDA_NEWS

#include "NewsArticlesScreen.h"

#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <NewsFeed.h>
#include <PimSettings.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "NewsShelf.h"
#include "NewsStatus.h"
#include "activities/ActivityManager.h"
#include "activities/pim/PimDeviceTime.h"
#include "activities/pim/PimNavigation.h"
#include "activities/pim/PimService.h"

namespace fui = freeink::ui;

namespace {

constexpr const char* kUnreadMark = "\xE2\x80\xA2 ";  // "• "
constexpr const char* kDot = " \xC2\xB7 ";            // " · "
constexpr size_t kFeedNameMax = 20;                   // bytes of a feed's name in All's rows

std::string_view view(const news::Str& s) { return std::string_view(s.data(), s.size()); }

// The row's id: two FNV-1a hashes of the feed and key.
pim::RecordId idOf(const news::ArticleRow& article) {
  pim::RecordId id{};
  uint64_t a = 1469598103934665603ULL ^ article.feed;
  uint64_t b = 1099511628211ULL + article.feed;
  for (const char c : article.key) {
    a = (a ^ static_cast<uint8_t>(c)) * 1099511628211ULL;
    b = (b ^ static_cast<uint8_t>(c)) * 1469598103934665603ULL;
  }
  for (int i = 0; i < 8; ++i) {
    id[i] = static_cast<uint8_t>(a >> (8 * i));
    id[8 + i] = static_cast<uint8_t>(b >> (8 * i));
  }
  if (id == pim::RecordId{}) id[0] = 1;  // zero means none to the history
  return id;
}

// "8 Dec" in the user's date order and zone, or "" when the date is unknown.
void formatArticleDate(const pim::ui::LocalTime& time, const news::Str& iso, char* out, const size_t size) {
  out[0] = '\0';
  int64_t ms = 0;
  if (iso.empty() || !news::parseDateMs(view(iso), ms)) return;
  uint32_t date = 0;
  uint16_t minute = 0;
  time.split(ms, date, minute);
  pim::ui::formatDate(out, size, date, pim::ui::DateStyle::DayMonth, PIM_SERVICE.settings().appearance.dateOrder,
                      pim::ui::kEnglishDateNames);
}

void appendPart(char* out, const size_t size, const char* part, const size_t length) {
  if (length == 0) return;
  const size_t used = strlen(out);
  if (used > 0) snprintf(out + used, size - used, "%s", kDot);
  const size_t at = strlen(out);
  snprintf(out + at, size - at, "%.*s", static_cast<int>(length), part);
}

}  // namespace

NewsArticlesScreen::NewsArticlesScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const int64_t anchor)
    : NewsListScreen("NewsArticles", renderer, mappedInput, pim::ui::AppSlot::Today), anchor(anchor) {}

int64_t NewsArticlesScreen::feedAnchor(const std::string_view folder) {
  if (folder.empty()) return 0;
  uint64_t hash = 1469598103934665603ULL;  // FNV-1a
  for (const char c : folder) hash = (hash ^ static_cast<uint8_t>(c)) * 1099511628211ULL;
  hash >>= 1;  // positive
  return hash == 0 ? 1 : static_cast<int64_t>(hash);
}

const char* NewsArticlesScreen::title() const {
  return titleText.empty() ? tr(STR_NEWS_ALL_ARTICLES) : titleText.c_str();
}

const char* NewsArticlesScreen::emptyText() const {
  switch (load) {
    case news::Load::Ok:
      return tr(STR_NEWS_NO_ARTICLES);
    case news::Load::Newer:
      return tr(STR_NEWS_NEWER);
    case news::Load::NoMemory:
      return tr(STR_NEWS_OUT_OF_MEMORY);
    case news::Load::Installing:
      return tr(STR_NEWS_INSTALLING);
    case news::Load::Bad:
    case news::Load::OtherFeed:
      break;
  }
  return tr(STR_NEWS_UNREADABLE);
}

void NewsArticlesScreen::reload() {
  news_shelf::FeedList list;
  news_shelf::loadFeeds(list, false);  // the indexes are read once, below
  // A feed removed meanwhile (say, from the plugin's page) shows All.
  int shown = -1;
  for (size_t i = 0; anchor != 0 && i < list.feeds.size(); ++i) {
    if (feedAnchor(view(list.feeds[i].folder)) == anchor) {
      shown = static_cast<int>(i);
      break;
    }
  }
  news::Vec<news::ArticleRow> articles;
  if (list.load == news::Load::Ok) news_shelf::loadArticles(list.feeds, shown, articles);
  pim::PVector<Row> loaded;
  loaded.reserve(articles.size());
  const pim_time::DeviceLocalTime time;
  for (news::ArticleRow& article : articles) {
    Row row;
    row.id = idOf(article);
    if (!article.read) row.label = kUnreadMark;
    if (article.title.empty()) {
      row.label.append(tr(STR_PIM_UNTITLED));
    } else {
      row.label.append(article.title.data(), article.title.size());
    }
    if (article.kept) appendPart(row.value, sizeof(row.value), tr(STR_NEWS_KEPT), strlen(tr(STR_NEWS_KEPT)));
    if (shown < 0 && article.feed < list.feeds.size()) {
      const news::Str& name = news_shelf::shownName(list.feeds[article.feed]);
      appendPart(row.value, sizeof(row.value), name.c_str(), pim::ui::utf8Cut(name.c_str(), name.size(), kFeedNameMax));
    }
    char date[pim::ui::kDateTextSize];
    formatArticleDate(time, article.date, date, sizeof(date));
    appendPart(row.value, sizeof(row.value), date, strlen(date));
    row.article = std::move(article);
    loaded.push_back(std::move(row));
  }
  pim::PString heading;
  if (shown >= 0) heading = news_shelf::shownName(list.feeds[shown]).c_str();
  {
    RenderLock lock;
    feed = shown;
    if (shown < 0) anchor = 0;
    load = list.load;
    feeds.swap(list.feeds);
    rows.swap(loaded);
    titleText.swap(heading);
    rowsChanged(true);
  }
  requestUpdate();
}

void NewsArticlesScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  const Row& row = rows[index];
  item.label = row.label.c_str();
  item.value = row.value;
  item.bold = !row.article.read;
}

news_shelf::ArticleRef NewsArticlesScreen::refOf(const Row& row) const {
  news_shelf::ArticleRef ref;
  if (row.article.feed < feeds.size()) {
    ref.url = feeds[row.article.feed].url;
    ref.folder = feeds[row.article.feed].folder;
  }
  ref.key = row.article.key;
  return ref;
}

// Opens the article in CrossPoint's reader (spec news-reading "Reading an
// article"); leaving the reader comes back to this list.
void NewsArticlesScreen::onRow(const uint32_t index) {
  if (index >= rows.size() || rows[index].article.feed >= feeds.size()) return;
  const Row& row = rows[index];
  const news::Str path = news::articlePath(news::feedDir(view(feeds[row.article.feed].folder)), view(row.article.file));
  app.clearTapFlash();
  // A refresh's keeping could delete it while it is open.
  if (const news_shelf::Status running = news_shelf::refreshStatus(); running != news_shelf::Status::Ok) {
    showMessage(tr(STR_NEWS_APP), news_status::shelfText(running));
    return;
  }
  if (!Storage.exists(path.c_str())) {
    showMessage(tr(STR_NEWS_APP), tr(STR_NEWS_MISSING));
    return;
  }
  news_shelf::markOpened(refOf(row));
  PimNavigation::markReturn();  // leaving the article comes back here
  activityManager.goToReader(std::string(path.c_str()));
}

void NewsArticlesScreen::onRowLongPress(const uint32_t index) {
  if (index >= rows.size()) return;
  enum Choice : uint8_t { kRead, kKeep, kDelete };
  const Row& row = rows[index];
  const char* labels[] = {row.article.read ? tr(STR_NEWS_MARK_UNREAD) : tr(STR_NEWS_MARK_READ),
                          row.article.kept ? tr(STR_NEWS_UNKEEP) : tr(STR_NEWS_KEEP_ARTICLE), tr(STR_DELETE)};
  const char* name = row.article.title.empty() ? tr(STR_PIM_UNTITLED) : row.article.title.c_str();
  const news_shelf::ArticleRef ref = refOf(row);
  const bool read = row.article.read;
  const bool kept = row.article.kept;
  const pim::PString title(name);
  showChoices(tr(STR_DETAILS), name, labels, 3, 0, [this, title, ref, read, kept](const int choice) {
    switch (choice) {
      case kRead:
        afterChange(news_shelf::setRead(ref, !read));
        return;
      case kKeep:
        afterChange(news_shelf::setKept(ref, !kept));
        return;
      case kDelete:
        deleteArticle(ref, title);
        return;
      default:
        return;
    }
  });
}

void NewsArticlesScreen::deleteArticle(const news_shelf::ArticleRef& ref, const pim::PString& title) {
  char message[160];
  snprintf(message, sizeof(message), tr(STR_NEWS_DELETE_ARTICLE_FORMAT), title.c_str());
  confirmAction(tr(STR_DELETE), message, tr(STR_DELETE), [this, ref] { afterChange(news_shelf::deleteArticle(ref)); });
}

#endif  // CROSSPDA_NEWS
