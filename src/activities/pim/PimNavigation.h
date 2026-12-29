#pragma once

#if CROSSPDA_PIM

#include <PimEntry.h>
#include <PimFrameLayout.h>
#include <PimSettings.h>

#include <memory>

class Activity;
class GfxRenderer;
class MappedInputManager;

// Moving between organiser screens (design D3, D4). Organiser screens
// replace each other, so ActivityManager's stack holds one of them, and
// PimService's history records where Back goes. Loop task only.
class PimNavigation {
 public:
  // Screen kinds stored in pim::ui::HistoryEntry::screen.
  enum ScreenKind : uint8_t {
    kScreenLauncher = 1,  // anchor.time: the page shown
    kScreenSettings = 2,
    kScreenButtonSettings = 3,
    kScreenNotes = 4,
    kScreenNoteView = 5,
    kScreenTrash = 6,
    kScreenTasks = 7,
    kScreenTaskView = 8,
    kScreenCalendar = 9,    // anchor.time: the day shown
    kScreenEventView = 10,  // anchor.time: the occurrence's date, or 0
    kScreenContacts = 11,
    kScreenContactView = 12,
    kScreenSearch = 13,
    kScreenTypingSettings = 14,
    kScreenLearnedWords = 15,
    kScreenSettingsSection = 16,  // anchor.time: settingsAnchor(section, group)
    kScreenOrganiserSettings = 17,
    // 18 and 20 were Today's settings pages; not reused.
    kScreenAgenda = 19,  // anchor.time: pim::ui::agendaAnchor()
    kScreenAgendaView = 21,
    kScreenWeatherPlaces = 22,
    kScreenWeather = 23,
    kScreenWeatherSettings = 24,
    kScreenClock = 25,  // anchor.time: the view shown
    kScreenSecuritySettings = 26,
    kScreenCalculator = 27,
    kScreenCalendarSettings = 28,
    kScreenAgendaCategories = 29,
    kScreenLauncherSettings = 30,
    kScreenBooks = 31,
    kScreenLibrary = 32,  // anchor.time: LibraryScreen::libraryAnchor(), the view and page
    kScreenBookmarks = 33,
    kScreenHighlights = 34,      // the books with highlights
    kScreenBookHighlights = 35,  // anchor.time: HighlightsScreen::bookKey(), the book
    kScreenHighlight = 36,       // item: pim::ui::highlightRef(), the highlight
    kScreenNews = 37,            // the feeds (news builds)
    kScreenNewsArticles = 38,    // anchor.time: NewsArticlesScreen::feedAnchor(), the feed or All
    kScreenSync = 39,
    kScreenRestore = 40,
    kScreenSyncSettings = 41,  // Settings > Sync (hub-desktop-redesign D14)
    kScreenProjects = 42,      // the Projects list (pim-projects D11)
    kScreenProjectView = 43,
  };

  // A CrossPoint settings section (SettingsSection) and Controls group
  // (ControlsGroup), as stored in a kScreenSettingsSection entry.
  static int64_t settingsAnchor(uint8_t section, uint8_t group) { return section | (group << 8); }

  // The home screen, the Launcher, with the history reset to it. Called by
  // ActivityManager::goHome(); `clean` makes its first draw a cleaning refresh.
  static std::unique_ptr<Activity> homeScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                              bool clean = false);
  // Before leaving the organiser for a book or a CrossPoint screen
  // (Transfer, Get books, Plugins): leaving that through goHome() comes back
  // to the screen in front now, if the history still ends there; Home in
  // the reader too. Opening any organiser screen forgets it.
  static void markReturn();
  static void forgetReturn();
  // The screen markReturn() recorded, or null (then goHome() shows Home).
  static std::unique_ptr<Activity> returnScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, bool clean);
  // The Launcher action: the home screen.
  static void openLauncher(GfxRenderer& renderer, MappedInputManager& mappedInput);
  // App strip and app actions: the Agenda at today or an app's list, over
  // the Launcher (Back returns home). False, and nothing changes, unless the
  // app's screen exists.
  static bool openApp(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app);
  // Opens a screen with no app of its own (on the Agenda slot, not highlighted), adding it to
  // the history.
  static void openScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, ScreenKind screen,
                         int64_t anchorTime = 0);
  // Settings from outside the organiser (the reader, a restart into
  // Network): the history reset to Home, Settings and, unless `section` is
  // SettingsSection::End, that section.
  static void openSettings(GfxRenderer& renderer, MappedInputManager& mappedInput, uint8_t section);
  // Opens a record's view from `app` (a list row or a link), adding it to
  // the history; `date` is the event occurrence opened (0 = its first).
  static void openItem(GfxRenderer& renderer, MappedInputManager& mappedInput, ScreenKind screen, pim::ui::AppSlot app,
                       const pim::RecordId& item, uint32_t date = 0);
  // As openItem(), in place of the current screen in the history.
  static void replaceItem(GfxRenderer& renderer, MappedInputManager& mappedInput, ScreenKind screen,
                          pim::ui::AppSlot app, const pim::RecordId& item, uint32_t date = 0);
  // The results of PIM_SERVICE.searchQuery() from `app`; with `replace`, in
  // place of the current screen.
  static void openSearch(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app, bool replace);
  // True if the organiser screen in front may show a private record: a PIN
  // is set, and private records are shown or the screen views one. Quick
  // Resume saves no sleep frame then.
  static bool mayShowPrivate();
  // Back: the previous screen, past views of items now hidden as private.
  // False at Home, where Back does nothing.
  static bool back(GfxRenderer& renderer, MappedInputManager& mappedInput);
};

#endif  // CROSSPDA_PIM
