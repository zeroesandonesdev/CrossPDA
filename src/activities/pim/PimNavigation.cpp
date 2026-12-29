#if CROSSPDA_PIM

#include "PimNavigation.h"

#include <Logging.h>
#include <PimHistory.h>

#include "AgendaScreen.h"
#include "BookmarksScreen.h"
#include "BooksScreen.h"
#include "CalculatorScreen.h"
#include "CalendarScreen.h"
#include "ClockScreen.h"
#include "ContactViewScreen.h"
#include "ContactsListScreen.h"
#include "EventViewScreen.h"
#include "HighlightsScreen.h"
#include "LauncherScreen.h"
#include "LearnedWordsScreen.h"
#include "LibraryScreen.h"
#include "NoteViewScreen.h"
#include "NotesListScreen.h"
#include "PimService.h"
#include "PimSettingsScreen.h"
#include "ProjectViewScreen.h"
#include "ProjectsListScreen.h"
#include "RestoreScreen.h"
#include "SearchResultsScreen.h"
#include "SettingsScreen.h"
#include "SettingsSectionScreen.h"
#include "SyncScreen.h"
#include "TaskViewScreen.h"
#include "TasksListScreen.h"
#include "TrashScreen.h"
#include "WeatherPlacesScreen.h"
#include "WeatherScreen.h"
#include "activities/ActivityManager.h"
#if CROSSPDA_NEWS
#include "activities/news/NewsArticlesScreen.h"
#include "activities/news/NewsFeedsScreen.h"
#endif

namespace {

// The home screen's entry: the Launcher.
pim::ui::HistoryEntry homeEntry() {
  pim::ui::HistoryEntry entry;
  entry.screen = PimNavigation::kScreenLauncher;
  entry.app = pim::ui::AppSlot::Today;
  return entry;
}

// Home under a strip app or Settings: the Launcher at the page it was left
// on, so Back returns there.
pim::ui::HistoryEntry homeEntryKeepingPage() {
  pim::ui::HistoryEntry entry = homeEntry();
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  if (!history.empty() && history.at(0).screen == PimNavigation::kScreenLauncher) entry.anchor = history.at(0).anchor;
  return entry;
}

std::unique_ptr<PimScreen> makeScreen(const pim::ui::HistoryEntry& entry, GfxRenderer& renderer,
                                      MappedInputManager& mappedInput);

bool isRecordView(const uint8_t screen) {
  return screen == PimNavigation::kScreenNoteView || screen == PimNavigation::kScreenTaskView ||
         screen == PimNavigation::kScreenEventView || screen == PimNavigation::kScreenContactView ||
         screen == PimNavigation::kScreenProjectView;
}

// The private item a record view shows (its own flag, or its series'), or null.
const pim::ItemSummary* privateViewed(const pim::ui::HistoryEntry& entry) {
  if (!isRecordView(entry.screen) || !PIM_SERVICE.isOpen()) return nullptr;
  const pim::ItemSummary* summary = PIM_SERVICE.store().summary(entry.item);
  return summary != nullptr && PIM_SERVICE.store().privateItem(*summary) ? summary : nullptr;
}

// A record view of an item hidden as private (going back after hiding
// them) is skipped; makeScreen() shows the home screen for one.
bool hiddenView(const pim::ui::HistoryEntry& entry) {
  const pim::ItemSummary* summary = privateViewed(entry);
  return summary != nullptr && PIM_SERVICE.store().hiddenPrivate(*summary);
}

std::unique_ptr<PimScreen> makeScreen(const pim::ui::HistoryEntry& entry, GfxRenderer& renderer,
                                      MappedInputManager& mappedInput) {
  if (hiddenView(entry)) return makeScreen(homeEntry(), renderer, mappedInput);
  switch (entry.screen) {
    case PimNavigation::kScreenSettings:
      return std::make_unique<SettingsScreen>(renderer, mappedInput);
    case PimNavigation::kScreenSettingsSection:
      return std::make_unique<SettingsSectionScreen>(renderer, mappedInput,
                                                     static_cast<SettingsSection>(entry.anchor.time & 0xFF),
                                                     static_cast<ControlsGroup>((entry.anchor.time >> 8) & 0xFF));
    case PimNavigation::kScreenOrganiserSettings:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::Main);
    case PimNavigation::kScreenButtonSettings:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::Buttons);
    case PimNavigation::kScreenTypingSettings:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::Typing);
    case PimNavigation::kScreenAgendaView:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::AgendaView);
    case PimNavigation::kScreenAgenda:
      return std::make_unique<AgendaScreen>(renderer, mappedInput, entry.anchor);
    case PimNavigation::kScreenWeatherPlaces:
      return std::make_unique<WeatherPlacesScreen>(renderer, mappedInput);
    case PimNavigation::kScreenWeather:
      return std::make_unique<WeatherScreen>(renderer, mappedInput);
    case PimNavigation::kScreenWeatherSettings:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::Weather);
    case PimNavigation::kScreenSecuritySettings:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::Security);
    case PimNavigation::kScreenCalendarSettings:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::Calendar);
    case PimNavigation::kScreenAgendaCategories:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::AgendaCategories);
    case PimNavigation::kScreenLauncherSettings:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::Launcher);
    case PimNavigation::kScreenSyncSettings:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::Sync);
    case PimNavigation::kScreenClock:
      return std::make_unique<ClockScreen>(renderer, mappedInput, static_cast<uint8_t>(entry.anchor.time));
    case PimNavigation::kScreenCalculator:
      return std::make_unique<CalculatorScreen>(renderer, mappedInput);
    case PimNavigation::kScreenSync:
      return std::make_unique<SyncScreen>(renderer, mappedInput);
    case PimNavigation::kScreenRestore:
      return std::make_unique<RestoreScreen>(renderer, mappedInput);
    case PimNavigation::kScreenBooks:
      return std::make_unique<BooksScreen>(renderer, mappedInput);
    case PimNavigation::kScreenLibrary:
      return std::make_unique<LibraryScreen>(renderer, mappedInput, entry.anchor.time);
    case PimNavigation::kScreenBookmarks:
      return std::make_unique<BookmarksScreen>(renderer, mappedInput);
    case PimNavigation::kScreenHighlights:
      return std::make_unique<HighlightsScreen>(renderer, mappedInput, 0);
    case PimNavigation::kScreenBookHighlights:
      return std::make_unique<HighlightsScreen>(renderer, mappedInput, entry.anchor.time);
    case PimNavigation::kScreenHighlight:
      return std::make_unique<HighlightViewScreen>(renderer, mappedInput, entry.item);
    case PimNavigation::kScreenLearnedWords:
      return std::make_unique<LearnedWordsScreen>(renderer, mappedInput);
    case PimNavigation::kScreenNotes:
      return std::make_unique<NotesListScreen>(renderer, mappedInput);
    case PimNavigation::kScreenNoteView:
      return std::make_unique<NoteViewScreen>(renderer, mappedInput, entry.item, entry.app);
    case PimNavigation::kScreenTasks:
      return std::make_unique<TasksListScreen>(renderer, mappedInput);
    case PimNavigation::kScreenTaskView:
      return std::make_unique<TaskViewScreen>(renderer, mappedInput, entry.item, entry.app);
    case PimNavigation::kScreenTrash:
      return std::make_unique<TrashScreen>(renderer, mappedInput);
    case PimNavigation::kScreenEventView:
      return std::make_unique<EventViewScreen>(renderer, mappedInput, entry.item, entry.app,
                                               static_cast<uint32_t>(entry.anchor.time));
    case PimNavigation::kScreenContacts:
      return std::make_unique<ContactsListScreen>(renderer, mappedInput);
    case PimNavigation::kScreenContactView:
      return std::make_unique<ContactViewScreen>(renderer, mappedInput, entry.item, entry.app);
    case PimNavigation::kScreenCalendar:
      return std::make_unique<CalendarScreen>(renderer, mappedInput, static_cast<uint32_t>(entry.anchor.time));
    case PimNavigation::kScreenSearch:
      return std::make_unique<SearchResultsScreen>(renderer, mappedInput, entry.app);
    case PimNavigation::kScreenProjects:
      return std::make_unique<ProjectsListScreen>(renderer, mappedInput);
    case PimNavigation::kScreenProjectView:
      return std::make_unique<ProjectViewScreen>(renderer, mappedInput, entry.item, entry.app);
#if CROSSPDA_NEWS
    case PimNavigation::kScreenNews:
      return std::make_unique<NewsFeedsScreen>(renderer, mappedInput);
    case PimNavigation::kScreenNewsArticles:
      return std::make_unique<NewsArticlesScreen>(renderer, mappedInput, entry.anchor.time);
#endif
    case PimNavigation::kScreenLauncher:
      return std::make_unique<LauncherScreen>(
          renderer, mappedInput,
          static_cast<uint8_t>(entry.anchor.time > 0 && entry.anchor.time < 256 ? entry.anchor.time : 0));
    default:
      LOG_ERR("PIM", "Unknown screen kind %u", static_cast<unsigned>(entry.screen));
      break;
  }
  return std::make_unique<LauncherScreen>(renderer, mappedInput);
}

}  // namespace

namespace {
// The screen kind markReturn() saw in front; 0: none. RAM only, so a
// restart (sleep) forgets it.
uint8_t returnKind = 0;
}  // namespace

void PimNavigation::markReturn() {
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  returnKind = history.empty() ? 0 : history.top().screen;
}

void PimNavigation::forgetReturn() { returnKind = 0; }

std::unique_ptr<Activity> PimNavigation::returnScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                      const bool clean) {
  const uint8_t kind = returnKind;
  returnKind = 0;
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  if (!pim::ui::returnsToMarked(kind, history)) return nullptr;
  std::unique_ptr<PimScreen> screen = makeScreen(history.top(), renderer, mappedInput);
  if (clean) screen->cleanFirstDraw();
  return screen;
}

std::unique_ptr<Activity> PimNavigation::homeScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                    const bool clean) {
  const pim::ui::HistoryEntry home = homeEntry();
  PIM_SERVICE.history().resetTo(home, nullptr);
  std::unique_ptr<PimScreen> screen = makeScreen(home, renderer, mappedInput);
  if (clean) screen->cleanFirstDraw();
  return screen;
}

void PimNavigation::openLauncher(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  activityManager.replaceActivity(homeScreen(renderer, mappedInput));
}

bool PimNavigation::openApp(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::AppSlot app) {
  pim::ui::HistoryEntry list;
  list.app = app;
  switch (app) {
    case pim::ui::AppSlot::Today:
      list.screen = kScreenAgenda;  // at today
      break;
    case pim::ui::AppSlot::Notes:
      list.screen = kScreenNotes;
      break;
    case pim::ui::AppSlot::Tasks:
      list.screen = kScreenTasks;
      break;
    case pim::ui::AppSlot::Calendar:
      list.screen = kScreenCalendar;
      break;
    case pim::ui::AppSlot::Contacts:
      list.screen = kScreenContacts;
      break;
    default:
      return false;
  }
  PIM_SERVICE.history().resetTo(homeEntryKeepingPage(), &list);
  activityManager.replaceActivity(makeScreen(list, renderer, mappedInput));
  return true;
}

void PimNavigation::openScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const ScreenKind screen,
                               const int64_t anchorTime) {
  pim::ui::HistoryEntry entry;
  entry.screen = screen;
  entry.app = pim::ui::AppSlot::Today;
  entry.anchor.time = anchorTime;
  PIM_SERVICE.history().push(entry);
  activityManager.replaceActivity(makeScreen(entry, renderer, mappedInput));
}

void PimNavigation::openSettings(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint8_t section) {
  pim::ui::HistoryEntry settings;
  settings.screen = kScreenSettings;
  PIM_SERVICE.history().resetTo(homeEntryKeepingPage(), &settings);
  if (section == static_cast<uint8_t>(SettingsSection::End)) {
    activityManager.replaceActivity(makeScreen(settings, renderer, mappedInput));
    return;
  }
  openScreen(renderer, mappedInput, kScreenSettingsSection,
             settingsAnchor(section, static_cast<uint8_t>(ControlsGroup::Root)));
}

void PimNavigation::openItem(GfxRenderer& renderer, MappedInputManager& mappedInput, const ScreenKind screen,
                             const pim::ui::AppSlot app, const pim::RecordId& item, const uint32_t date) {
  pim::ui::HistoryEntry entry;
  entry.screen = screen;
  entry.app = app;
  entry.item = item;
  entry.anchor.time = date;
  PIM_SERVICE.history().push(entry);
  activityManager.replaceActivity(makeScreen(entry, renderer, mappedInput));
}

void PimNavigation::replaceItem(GfxRenderer& renderer, MappedInputManager& mappedInput, const ScreenKind screen,
                                const pim::ui::AppSlot app, const pim::RecordId& item, const uint32_t date) {
  PIM_SERVICE.history().pop();
  openItem(renderer, mappedInput, screen, app, item, date);
}

void PimNavigation::openSearch(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::AppSlot app,
                               const bool replace) {
  if (replace) PIM_SERVICE.history().pop();
  pim::ui::HistoryEntry entry;
  entry.screen = kScreenSearch;
  entry.app = app;
  PIM_SERVICE.history().push(entry);
  activityManager.replaceActivity(makeScreen(entry, renderer, mappedInput));
}

bool PimNavigation::mayShowPrivate() {
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.pinSet()) return false;  // no PIN: nothing to keep from view
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  return PIM_SERVICE.privateShown() || (!history.empty() && privateViewed(history.top()) != nullptr);
}

bool PimNavigation::back(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  if (!history.pop()) return false;
  while (hiddenView(history.top()) && history.pop()) {
  }
  activityManager.replaceActivity(makeScreen(history.top(), renderer, mappedInput));
  return true;
}

#endif  // CROSSPDA_PIM
