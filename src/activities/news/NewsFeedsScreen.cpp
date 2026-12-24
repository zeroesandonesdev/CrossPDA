#if CROSSPDA_NEWS

#include "NewsFeedsScreen.h"

#include <I18n.h>
#include <Logging.h>

#include <cstdio>
#include <string>

#include "NewsArticlesScreen.h"
#include "NewsShelf.h"
#include "NewsStatus.h"
#include "activities/home/FileBrowserActivity.h"
#include "activities/pim/PimNavigation.h"
#include "activities/util/KeyboardEntryActivity.h"

namespace fui = freeink::ui;

namespace {

enum Action : uint8_t { kRefresh, kNew };
enum Editor : uint8_t { kName, kAddress, kUser, kPassword, kFullText, kSave, kEditorRows };

constexpr size_t kNameMax = 80;
constexpr size_t kUrlMax = 2048;  // FORMAT.md "Limits": a field's longest
constexpr size_t kLoginMax = 128;
constexpr uint16_t kKeepChoices[] = {10, 25, 50, 100, 0};
constexpr int kKeepCount = sizeof(kKeepChoices) / sizeof(kKeepChoices[0]);

std::string_view view(const news::Str& s) { return std::string_view(s.data(), s.size()); }
std::string toStd(const news::Str& s) { return std::string(s.data(), s.size()); }
news::Str toStr(const std::string& s) { return news::Str(s.data(), s.size()); }

const char* keepLabel(const uint16_t keep, char* buffer, const size_t size) {
  if (keep == 0) return tr(STR_PIM_ALL);
  snprintf(buffer, size, "%u", static_cast<unsigned>(keep));
  return buffer;
}

const char* sleepLabel(const uint8_t hours, char* buffer, const size_t size) {
  if (hours == 0) return tr(STR_STATE_OFF);
  if (hours == 1) return tr(STR_NEWS_EVERY_HOUR);
  snprintf(buffer, size, tr(STR_NEWS_EVERY_HOURS_FORMAT), static_cast<unsigned>(hours));
  return buffer;
}

}  // namespace

NewsFeedsScreen::NewsFeedsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : NewsListScreen("NewsFeeds", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* NewsFeedsScreen::title() const { return tr(STR_NEWS_APP); }

const char* NewsFeedsScreen::actionLabel(const uint8_t index) const {
  return index == kRefresh ? refreshLabel() : tr(STR_PIM_NEW);
}

void NewsFeedsScreen::onAction(const uint8_t index) {
  if (index == kRefresh) {
    onRefresh();
  } else {
    chooseNew();
  }
}

void NewsFeedsScreen::reload() {
  news_shelf::FeedList loaded;
  news_shelf::loadFeeds(loaded);
  pim::PVector<pim::PString> texts;
  texts.reserve(loaded.feeds.size() + 1);
  char text[32];
  for (size_t row = 0; row <= loaded.feeds.size(); ++row) {
    const uint32_t unread = row == 0 ? loaded.unread : loaded.feeds[row - 1].unread;
    text[0] = '\0';
    if (unread > 0) snprintf(text, sizeof(text), tr(STR_NEWS_UNREAD_FORMAT), static_cast<unsigned>(unread));
    texts.emplace_back(text);
  }
  {
    RenderLock lock;
    list.load = loaded.load;
    list.keep = loaded.keep;
    list.sleepHours = loaded.sleepHours;
    list.unread = loaded.unread;
    list.feeds.swap(loaded.feeds);
    unreadText.swap(texts);
    rowsChanged(true);
  }
  requestUpdate();
}

uint32_t NewsFeedsScreen::listCount() const {
  return list.load != news::Load::Ok || list.feeds.empty() ? 0 : static_cast<uint32_t>(list.feeds.size() + 1);
}

void NewsFeedsScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  if (index == 0) {
    item.label = tr(STR_NEWS_ALL_ARTICLES);
  } else {
    const news_shelf::Feed& feed = list.feeds[index - 1];
    item.label = news_shelf::shownName(feed).c_str();
  }
  if (index < unreadText.size()) item.value = unreadText[index].c_str();
}

pim::RecordId NewsFeedsScreen::rowId(const uint32_t index) const {
  pim::RecordId id{};
  id[0] = static_cast<uint8_t>(index + 1);  // feeds have no record: the row is enough to restore the page
  return id;
}

const char* NewsFeedsScreen::emptyText() const {
  switch (list.load) {
    case news::Load::Ok:
      return tr(STR_NEWS_NO_FEEDS);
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

void NewsFeedsScreen::onRow(const uint32_t index) {
  if (index > list.feeds.size()) return;
  app.clearTapFlash();
  const std::string_view folder = index == 0 ? std::string_view() : view(list.feeds[index - 1].folder);
  PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenNewsArticles,
                            NewsArticlesScreen::feedAnchor(folder));
}

void NewsFeedsScreen::onRowLongPress(const uint32_t index) {
  if (index > list.feeds.size()) return;
  enum Choice : uint8_t { kEdit, kRemove, kKeep, kSleep, kImport };
  Choice choices[5];
  const char* labels[5];
  int count = 0;
  if (index > 0) {
    choices[count] = kEdit;
    labels[count++] = tr(STR_NEWS_EDIT_FEED);
    choices[count] = kRemove;
    labels[count++] = tr(STR_PIM_REMOVE);
  }
  char keep[16];
  char keepText[48];
  snprintf(keepText, sizeof(keepText), tr(STR_NEWS_KEEP_FORMAT), keepLabel(list.keep, keep, sizeof(keep)));
  choices[count] = kKeep;
  labels[count++] = keepText;
  char every[24];
  char sleepText[64];
  snprintf(sleepText, sizeof(sleepText), tr(STR_NEWS_SLEEP_REFRESH_FORMAT),
           sleepLabel(list.sleepHours, every, sizeof(every)));
  choices[count] = kSleep;
  labels[count++] = sleepText;
  choices[count] = kImport;
  labels[count++] = tr(STR_NEWS_IMPORT_OPML);
  const size_t place = index - 1;
  const char* name = index == 0 ? tr(STR_NEWS_ALL_ARTICLES) : news_shelf::shownName(list.feeds[place]).c_str();
  showChoices(tr(STR_DETAILS), name, labels, count, 0, [this, choices, count, place](const int choice) {
    if (choice < 0 || choice >= count) return;
    switch (choices[choice]) {
      case kEdit:
        editFeed(place);
        return;
      case kRemove:
        removeFeed(place);
        return;
      case kKeep:
        chooseKeep();
        return;
      case kSleep:
        chooseSleepRefresh();
        return;
      case kImport:
        importOpml();
        return;
    }
  });
}

void NewsFeedsScreen::chooseNew() {
  const char* labels[] = {tr(STR_NEWS_ADD_FEED), tr(STR_NEWS_IMPORT_OPML)};
  showOptions(tr(STR_PIM_NEW), labels, 2, 0, [this](const int choice) {
    if (choice == 0) addFeed();
    if (choice == 1) importOpml();
  });
}

// The address first: a feed is nothing without one.
void NewsFeedsScreen::addFeed() {
  if (list.load != news::Load::Ok) {
    showMessage(tr(STR_NEWS_APP), emptyText());
    return;
  }
  typeText(tr(STR_NEWS_FEED_URL), "https://", kUrlMax, false, [this](const std::string* text) {
    if (text == nullptr) return;
    auto draft = std::make_shared<Draft>();
    draft->fields.url = toStr(*text);
    showEditor(draft);
  });
}

void NewsFeedsScreen::editFeed(const size_t place) {
  if (place >= list.feeds.size()) return;
  const news_shelf::Feed& feed = list.feeds[place];
  auto draft = std::make_shared<Draft>();
  draft->adding = false;
  draft->place = place;
  draft->url = feed.url;
  draft->fields.name = feed.name;
  draft->fields.url = feed.url;
  draft->fields.user = feed.user;
  draft->fields.password = feed.password;
  draft->fields.fullText = feed.fullText;
  showEditor(draft);
}

void NewsFeedsScreen::showEditor(std::shared_ptr<Draft> draft) {
  const news_shelf::FeedFields& f = draft->fields;
  // The popup copies its labels.
  char rows[kEditorRows][96];
  snprintf(rows[kName], sizeof(rows[kName]), tr(STR_NEWS_NAME_FORMAT), f.name.empty() ? f.url.c_str() : f.name.c_str());
  snprintf(rows[kAddress], sizeof(rows[kAddress]), tr(STR_NEWS_URL_FORMAT), f.url.c_str());
  snprintf(rows[kUser], sizeof(rows[kUser]), tr(STR_NEWS_USER_FORMAT),
           f.user.empty() ? tr(STR_NONE_OPT) : f.user.c_str());
  snprintf(rows[kPassword], sizeof(rows[kPassword]), tr(STR_NEWS_PASSWORD_FORMAT),
           f.password.empty() ? tr(STR_NONE_OPT) : tr(STR_NEWS_PASSWORD_SET));
  snprintf(rows[kFullText], sizeof(rows[kFullText]), tr(STR_NEWS_FULL_TEXT_FORMAT),
           f.fullText ? tr(STR_STATE_ON) : tr(STR_STATE_OFF));
  snprintf(rows[kSave], sizeof(rows[kSave]), "%s", tr(STR_NEWS_SAVE));
  const char* labels[kEditorRows];
  for (int i = 0; i < kEditorRows; ++i) labels[i] = rows[i];
  // The password note stays in view while any field is edited (spec
  // news-feeds "Feed list").
  showChoices(draft->adding ? tr(STR_NEWS_ADD_FEED) : tr(STR_NEWS_EDIT_FEED), tr(STR_NEWS_PASSWORD_NOTE), labels,
              kEditorRows, draft->adding ? kSave : 0, [this, draft](const int choice) {
                // Each keyboard comes back to the editor, typed or not.
                const auto field = [this, draft](news::Str& value) {
                  return [this, draft, &value](const std::string* text) {
                    if (text != nullptr) value = toStr(*text);
                    showEditor(draft);
                  };
                };
                news_shelf::FeedFields& fields = draft->fields;
                switch (choice) {
                  case kName:
                    typeText(tr(STR_PIM_NAME), toStd(fields.name), kNameMax, true, field(fields.name));
                    return;
                  case kAddress:
                    typeText(tr(STR_NEWS_FEED_URL), toStd(fields.url), kUrlMax, false, field(fields.url));
                    return;
                  case kUser:
                    typeText(tr(STR_USERNAME), toStd(fields.user), kLoginMax, false, field(fields.user));
                    return;
                  case kPassword:
                    typePassword(field(fields.password), toStd(fields.password));
                    return;
                  case kFullText:
                    fields.fullText = !fields.fullText;
                    showEditor(draft);
                    return;
                  case kSave:
                    saveDraft(draft);
                    return;
                  default:
                    return;
                }
              });
}

// CrossPoint's keyboard, as for the KOReader password: the text is masked
// until shown.
void NewsFeedsScreen::typePassword(std::function<void(const std::string*)> onText, const std::string& start) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_PASSWORD), start, kLoginMax,
                                                           InputType::Password);
  if (!keyboard) {
    LOG_ERR("NEWS", "OOM: keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [onText = std::move(onText)](const ActivityResult& result) {
    const auto* typed = result.isCancelled ? nullptr : std::get_if<KeyboardResult>(&result.data);
    onText(typed ? &typed->text : nullptr);
  });
}

void NewsFeedsScreen::saveDraft(const std::shared_ptr<Draft>& draft) {
  const news_shelf::Status result = draft->adding ? news_shelf::addFeed(draft->fields)
                                                  : news_shelf::editFeed(draft->place, view(draft->url), draft->fields);
  if (result == news_shelf::Status::Ok) {
    reload();
    return;
  }
  // The draft comes back after the reason, so nothing typed is lost.
  showMessage(tr(STR_NEWS_APP), news_status::shelfText(result), [this, draft] { showEditor(draft); });
}

void NewsFeedsScreen::removeFeed(const size_t place) {
  if (place >= list.feeds.size()) return;
  const news::Str url = list.feeds[place].url;
  const char* labels[] = {tr(STR_NEWS_REMOVE_KEEP_ARTICLES), tr(STR_NEWS_REMOVE_DELETE_ARTICLES)};
  char headline[160];
  snprintf(headline, sizeof(headline), tr(STR_NEWS_REMOVE_FEED_FORMAT),
           news_shelf::shownName(list.feeds[place]).c_str());
  showChoices(tr(STR_PIM_REMOVE), headline, labels, 2, 0, [this, place, url](const int choice) {
    if (choice != 0 && choice != 1) return;
    afterChange(news_shelf::removeFeed(place, view(url), choice == 1));
  });
}

void NewsFeedsScreen::chooseKeep() {
  char numbers[kKeepCount][8];
  const char* labels[kKeepCount];
  int current = 2;  // 50
  for (int i = 0; i < kKeepCount; ++i) {
    labels[i] = keepLabel(kKeepChoices[i], numbers[i], sizeof(numbers[i]));
    if (kKeepChoices[i] == list.keep) current = i;
  }
  showChoices(tr(STR_NEWS_KEEP), tr(STR_NEWS_KEEP_NOTE), labels, kKeepCount, current, [this](const int choice) {
    if (choice < 0 || choice >= kKeepCount) return;
    afterChange(news_shelf::setKeep(kKeepChoices[choice]));
  });
}

void NewsFeedsScreen::chooseSleepRefresh() {
  constexpr int count = static_cast<int>(news::kSleepRefreshChoices);
  char texts[count][24];
  const char* labels[count];
  int current = 0;
  for (int i = 0; i < count; ++i) {
    labels[i] = sleepLabel(news::kSleepRefreshHours[i], texts[i], sizeof(texts[i]));
    if (news::kSleepRefreshHours[i] == list.sleepHours) current = i;
  }
  showChoices(tr(STR_NEWS_SLEEP_REFRESH), tr(STR_NEWS_SLEEP_REFRESH_NOTE), labels, count, current,
              [this](const int choice) {
                if (choice < 0 || choice >= count) return;
                afterChange(news_shelf::setSleepRefresh(news::kSleepRefreshHours[choice]));
              });
}

// As the organiser's Import (group 12): Files in a picking mode, showing
// folders and .opml/.xml files.
void NewsFeedsScreen::importOpml() {
  auto chooser =
      makeUniqueNoThrow<FileBrowserActivity>(renderer, mappedInput, "/", FileBrowserActivity::Mode::PickOpml);
  if (!chooser) {
    LOG_ERR("NEWS", "OOM: OPML chooser");
    return;
  }
  chooser->useOrganiserLook();  // no app strip: leaving goes back here
  app.clearTapFlash();
  startActivityForResult(std::move(chooser), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    const auto* chosen = std::get_if<FilePathResult>(&result.data);
    if (!chosen) return;
    size_t found = 0;
    size_t added = 0;
    const news_shelf::Status status = news_shelf::importOpml(chosen->path.c_str(), found, added);
    if (status != news_shelf::Status::Ok) {
      showMessage(tr(STR_NEWS_IMPORT_OPML), news_status::shelfText(status));
      return;
    }
    reload();
    char summary[64];
    snprintf(summary, sizeof(summary), tr(STR_NEWS_OPML_RESULT_FORMAT), static_cast<unsigned>(found),
             static_cast<unsigned>(added));
    showMessage(tr(STR_NEWS_IMPORT_OPML), summary);
  });
}

#endif  // CROSSPDA_NEWS
