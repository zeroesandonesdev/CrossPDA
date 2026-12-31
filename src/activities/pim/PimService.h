#pragma once

#if CROSSPDA_PIM

#include <PimCategories.h>
#include <PimClock.h>
#include <PimDevice.h>
#include <PimHistory.h>
#include <PimList.h>
#include <PimRefreshPolicy.h>
#include <PimSdFileSystem.h>
#include <PimSettings.h>
#include <PimStatusStrip.h>
#include <PimStore.h>
#include <PimStoreGate.h>
#include <PimWake.h>
#include <PimWords.h>

#include <atomic>
#include <memory>
#include <string>

class Dictionary;

// Owns the one organiser store. Use it from the main loop task only, except
// where a member says otherwise.
class PimService {
 public:
  static PimService& getInstance() {
    static PimService instance;
    return instance;
  }
  PimService(const PimService&) = delete;
  PimService& operator=(const PimService&) = delete;

  // Called once from loop() after the first frame: opens the store, reads the
  // settings, makes sure the default notebook exists and writes a backup when
  // one is due. Times go to the serial log.
  // `backupLater`: the backup check waits for runPendingBackup(), so a
  // store opened before the first screen doesn't delay it more.
  void begin(bool backupLater = false);
  void runPendingBackup();
  // Before a firmware install (spec firmware-updates): writes a backup.
  // Returns nullptr to go ahead, or the message to show when the install must
  // stop (backup failed, or clock not set). A store that isn't open or isn't
  // writable is skipped and the install proceeds, so an update can still fix it.
  const char* backupBeforeUpdate();
  bool isOpen() const { return opened; }
  // A foreground sync (Sync, Pair, a Wait for computer session) holds the
  // store: the loop task's alarm check, learned-word saves, wake planning
  // and loop pass skip it, and the worker skips the gate. A background sync
  // never holds it: the gate (storeGate()) guards the data step by step.
  // Set and cleared by the sync job; any task reads.
  void holdForSync(bool held) { syncHold.store(held); }
  bool syncHeld() const { return syncHold.load(); }
  // After a sync wrote records or a backup was restored: settings, learned
  // words, cursors, marks and the lock state read again from the store.
  // Loop task, with the hold released. `keepLearnedWords`: words learned and
  // not yet saved stay (a sync: area 10 is not synced); a restore drops them.
  void reloadAfterStoreChange(bool keepLearnedWords = false);

  // The store's lock between the loop task and the sync worker (design D15;
  // PimStoreGate.h has the lock order). Any task.
  pim::sync::StoreGate& storeGate() { return gate; }
  // False if the gate's mutex could not be made: no sync job starts.
  bool storeLockOk() const { return storeLock.made(); }
  // The loop task's hold on the store for one loop pass: taken at the start,
  // released before the pass's delay and at every return. Skipped while a
  // foreground sync holds the store (syncHeld): the loop leaves the store
  // alone then. A pass that wrote items (the tasks tidy too) counts as a
  // device edit for background sync.
  class LoopPass {
   public:
    LoopPass();
    ~LoopPass() { release(); }
    void release();
    LoopPass(const LoopPass&) = delete;
    LoopPass& operator=(const LoopPass&) = delete;

   private:
    bool held = false;
    bool wasOpen = false;  // opening the store is not an edit
    uint32_t versionAtStart = 0;
    uint64_t ownAtStart = 0;
  };
  // millis() of the last pass that changed items. Loop task.
  unsigned long lastEditMs() const { return lastEdit; }
  // Reloads what this keeps from the store once a sync worker wrote it
  // (StoreGate::changes()), and moves storeRows() so screens rebuild their
  // rows. Loop task, holding the gate; nothing while a foreground sync holds
  // the store (the next pass after it does it).
  void checkStoreChanges();
  uint32_t storeRows() const { return rowsVersion; }
  // The one-time tasks tidy (tasks-without-notebooks D4), due after the
  // store opens and after every reloadAfterStoreChange() (a sync wrote
  // records, or a restore). loop() runs it after checkStoreChanges() and
  // after begin(), so never on the way to sleep; nothing while a foreground
  // sync holds the store. A tidy with splits writes a backup first; if that
  // fails it waits for the next open. Steps that fail stay due, up to
  // kTidyTries runs a boot. `showWait` draws the wait screen when there are
  // more than kTidyWaitSteps steps. True if it wrote anything (screens
  // redraw in full). Loop task.
  static constexpr size_t kTidyWaitSteps = 50;
  static constexpr uint8_t kTidyTries = 3;
  bool tidyIfDue(void (*showWait)());
  // Background sync waits while it is due, so no session reads a mixed item.
  bool tidyPending() const { return tidyDue; }
  // Check isOpen() first, and writable() before offering edits.
  pim::PimStore& store() { return pimStore; }
  // Defaults until the store has opened (design D13). Change settings only
  // through the setters below; reload after a backup restore, or the next save
  // writes the old values back. The render task may read it under RenderLock,
  // which the setters take while they change it: don't call them holding it.
  const pim::ui::PimSettings& settings() const { return currentSettings; }
  // Save one area; the in-memory copy changes only if the save worked. Start
  // from a copy of settings() so fields from newer firmware are kept.
  bool setAppearance(const pim::ui::AppearanceSettings& appearance);
  // The reader's status bar at the top (area 2 tag 7); the bottom until the
  // store opens. Render task: RenderLock guards the copy.
  bool readingBarTop() const { return opened && currentSettings.appearance.readingBarTop; }
  bool setHome(const pim::ui::HomeSettings& home);
  bool setNavigation(const pim::ui::NavigationSettings& navigation);
  bool setCalendar(const pim::ui::CalendarSettings& calendar);
  bool setItems(const pim::ui::ItemSettings& items);
  bool setTyping(const pim::ui::TypingSettings& typing);
  bool setWeather(const pim::ui::WeatherSettings& weather);
  bool setClock(const pim::ui::ClockSettings& clockSettings);
  bool setClockState(const pim::ui::ClockState& state);
  bool setSync(const pim::ui::SyncSettings& sync);

  // Word suggestions (design D12). Loop task only.
  // Up to pim::ui::kSuggestions words for the word being typed; none until it
  // has pim::ui::kSuggestFromBytes bytes.
  size_t suggest(const char* typed, size_t length, pim::PString* out);
  // The user's learned words, kept up to date by every save. They are
  // written to the store (settings area 10) at most every 5 minutes, and by
  // saveLearnedWordsNow(): each write is the whole list (owner's choice,
  // 2026-12-11).
  const pim::ui::LearnedWords& learnedWords() const { return learned; }
  bool forgetWord(const char* word, size_t length);
  // Before sleep, a restart, USB drive mode or a firmware install. Loop task.
  void saveLearnedWordsNow();
  // Looks for the word list and the dictionary's index again: either may have
  // been copied or built since the last look. Called when an editor opens.
  void recheckWordSources();
  // The common-words lists on the card: "en-GB" for /CrossPDA/words/en-GB.txt.
  void wordLists(pim::PVector<pim::PString>& names);

  // The notebook each app shows (spec pim-navigation), zero = All. Kept in
  // RAM only: All after a restart. The render task may read both getters
  // under RenderLock; pickNotebook() changes them under it.
  const pim::RecordId& currentNotebook(pim::ui::AppSlot app) const;
  const pim::PString& currentNotebookName(pim::ui::AppSlot app) const;  // empty = All
  // Shows `notebook` in `app` and records it as recently picked.
  void pickNotebook(pim::ui::AppSlot app, const pim::RecordId& notebook);
  // Pins or unpins a notebook; false if it couldn't be changed or saved.
  bool togglePinnedNotebook(const pim::RecordId& notebook);

  // Local date (YYYYMMDD) and seconds since midnight; false until the clock is
  // trusted. Any task.
  bool localNow(uint32_t& date, uint32_t& seconds);
  // A stored time (ms since 1970, UTC) as the local date and seconds of the day.
  static void localTime(int64_t ms, uint32_t& date, uint32_t& seconds);
  // UTC ms since 1970, 0 while the clock is not trusted. Any task.
  int64_t nowMs() { return clock.nowMs(); }
  // The card, for files the store doesn't own (the reading log). Loop task.
  pim::FileSystem& fileSystem() { return fs; }
  // Records a book opening for the Agenda (PimReadingLog.h); nothing while
  // the clock is not trusted. Loop task, once per opening.
  void bookOpened(const std::string& path, const std::string& title);

  // Each app's category filter (design D28, D40), kept in RAM like the
  // notebooks, and the shown category's name. The render task may read the
  // name under RenderLock; pickCategory() changes both under it. A
  // category that no longer exists shows All (dropMissingCategory()).
  // Loop task.
  const pim::ui::CategoryFilter& categoryFilter(pim::ui::AppSlot app) const;
  const pim::PString& categoryFilterName(pim::ui::AppSlot app) const;
  void pickCategory(pim::ui::AppSlot app, const pim::ui::CategoryFilter& filter);
  void dropMissingCategory(pim::ui::AppSlot app);

  // The Tasks list's Show... choices, kept in RAM like the notebooks.
  // Loop task only.
  pim::ui::TaskShow taskShow = pim::ui::TaskShow::Open;
  pim::ui::TaskSort taskSort = pim::ui::TaskSort::Priority;
  pim::ui::TaskRange taskRange = pim::ui::TaskRange::Any;
  // The Tasks list's Show..., Project (pim-projects D17), the same way.
  enum class TaskProjectShow : uint8_t { All, None, Project };
  TaskProjectShow taskProjectShow = TaskProjectShow::All;
  pim::RecordId taskProject{};  // with Project

  // The status strip's marks (pim::ui::markBit). Any task; screens redraw the
  // strip within a second of a change.
  void setStatusMark(pim::ui::StatusMark mark, bool on) {
    if (on) {
      marks.fetch_or(pim::ui::markBit(mark));
    } else {
      marks.fetch_and(static_cast<uint8_t>(~pim::ui::markBit(mark)));
    }
  }
  uint8_t statusMarks() const { return marks.load(); }

  // Shared by every organiser screen, so app switches are seen. Render task only.
  pim::ui::RefreshPolicy& refreshPolicy() { return policy; }
  // Where Back goes (design D4); see PimNavigation. Loop task only.
  pim::ui::ScreenHistory& history() { return screenHistory; }
  // The last global search and the role listed first (0: none), shown by
  // the results screen (design D34); with searchOnlyFirst(), only that role
  // (the Projects list's Search). Loop task only.
  pim::PString& searchQuery() { return lastSearch; }
  uint8_t& searchFirstRole() { return lastSearchRole; }
  bool& searchOnlyFirst() { return lastSearchOnly; }
  // The shared alarm and timer check (PimScreen): the last alarm shown, and
  // the timer end and late snooze whose notices were shown, so a failed save
  // can't repeat them. Loop task only.
  pim::ui::DueCursor& clockDueCursor() { return dueCursor; }
  int64_t& timerNoticeShown() { return shownTimerEnd; }
  int64_t& lateSnoozeShown() { return shownLateSnooze; }
  // Alarms are checked from when the store opens. After a timed wake, call
  // this with the time sleep began, so what fell due while asleep rings
  // late, once: each repeating alarm's last time only, and at most
  // kCatchUpEvents event alarms. Loop task only.
  void seedCursors(int64_t fromMs);
  // A cursor ahead of `nowMs` (the clock was set, or moved back) starts again
  // from `nowMs`.
  void resetCursorsIfAhead(int64_t nowMs);
  // Event alarms (design D15): the next one due at or before `nowMs`, if
  // any, after the last one shown. The search is kept until the store or the
  // device zone changes or a day passes, so the check each second reads
  // nothing. With nothing due, the cursor moves on to `nowMs`: an alarm
  // time already past when an event is saved or imported doesn't ring.
  const pim::ui::EventAlarm* dueEventAlarm(int64_t nowMs);
  void eventAlarmShown(const pim::ui::EventAlarm& shown);
  // What to arm before deep sleep: the next timer end, alarm, snooze or
  // event alarm after those shown, or a recheck in a week (design D15).
  // Call it on the loop task with the store open.
  pim::ui::WakeTarget nextWake();
  // Where the alarm check resumes after a sleep that starts at
  // `sleepStartMs`: the earliest of it and the shown-alarm cursors, which
  // stand still on screens with no notices (pim::ui::sleepSeedMs).
  int64_t sleepSeedMs(int64_t sleepStartMs) const { return pim::ui::sleepSeedMs(sleepStartMs, dueCursor, eventCursor); }

  // Private records (spec pim-item-screens, design D16): while a PIN is
  // set they are hidden until shown with it; with no PIN they are always
  // shown. Kept in RAM, so sleep (a restart) hides them again. The status
  // strip's private mark shows while a PIN is set and they are shown.
  // Loop task.
  bool privateShown() const { return pimStore.privateShown(); }
  void setPrivateShown(bool shown);
  // The PIN (spec pim-security): set, checked and removed here. Wrong tries
  // wait as pim::ui::pinWaitMs() says; the count and the wait are kept in
  // RTC memory, so sleep or a restart doesn't end them. Each check's time
  // is logged.
  // True if a PIN is set, readable or not: an unreadable one matches no
  // entry, so private records stay hidden (it can be replaced or removed).
  bool pinSet() const { return currentSettings.typing.hasPin(); }
  bool pinUnreadable() const { return currentSettings.typing.pinUnreadable(); }
  bool checkPin(const char* pin, size_t length);
  uint32_t pinWaitMs() const;  // before another try is taken; 0: now
  // A new random salt each time, and hides private records; false if `pin`
  // isn't 4-8 digits or the save failed. Removing shows them.
  bool setPin(const char* pin, size_t length);
  bool removePin();
  // Lock on wake (spec pim-security, design D16), kept in RTC memory. Only
  // a readable PIN locks: an unreadable one could never be entered.
  bool lockArmed() const {
    return currentSettings.typing.pin.isSet() && currentSettings.typing.wakeLock != pim::ui::WakeLock::Off;
  }
  // Before begin(): whether this boot may lock, from what was saved in RTC
  // memory (pim::ui::lockMayBeDue()).
  static bool lockMayBeDue(bool sleepWake, bool silentReboot);
  // After begin(): whether the lock screen shows now.
  bool lockDueAtWake();
  // Set while the lock screen shows, until the PIN is entered, so a sleep
  // or restart on the lock screen locks again.
  static void setLocked(bool locked);
  static bool locked();
  // Before deep sleep: saves the sleep start, the lock setting and the PIN
  // wait, and empties the clipboard.
  void noteSleep();

  // The clipboard (design D38): one text in PSRAM, never saved, so a sleep or
  // restart empties it, as do hiding private records and the lock screen. Cut to pim::ui::kClipboardMax between
  // characters. Loop task.
  void setClipboard(const char* text, size_t length);
  const pim::PString& clipboard() const { return clip; }
  bool hasClipboard() const { return !clip.empty(); }
  void clearClipboard() { pim::PString().swap(clip); }  // frees it

 private:
  PimService();
  ~PimService();
  void backupIfDue();
  // The status strip's alarm mark, from the clock settings and state.
  void updateClockMark();
  void learnFrom(const pim::Item* before, const pim::Item& after);
  void learnName(const pim::PString& before, const pim::PString& after);
  size_t dictionaryWords(const char* typed, size_t length, pim::PString* out);
  void learnedWordsChanged();

  // A FreeRTOS recursive mutex.
  class RtosStoreLock final : public pim::sync::StoreLock {
   public:
    RtosStoreLock();
    bool take(uint32_t waitMs) override;
    void give() override;
    bool made() const { return handle != nullptr; }

   private:
    void* handle = nullptr;  // SemaphoreHandle_t
  };
  RtosStoreLock storeLock;
  pim::sync::StoreGate gate{storeLock};
  uint32_t seenChanges = 0;
  uint32_t rowsVersion = 0;
  unsigned long lastEdit = 0;

  // Declared before pimStore, which keeps references to them.
  pim::SdFileSystem fs;
  pim::TrustedWallClock clock;
  pim::EspRandomSource random;
  pim::PimStore pimStore;
  pim::ui::PimSettings currentSettings;
  bool opened = false;
  bool backupPending = false;
  bool tidyDue = false;
  uint8_t tidyRuns = 0;  // this boot's runs that had work
  bool tidyBackedUp = false;
  std::atomic<uint8_t> marks{0};
  std::atomic<bool> syncHold{false};
  pim::ui::RefreshPolicy policy;
  pim::ui::ScreenHistory screenHistory;
  pim::RecordId notebooks[pim::ui::kAppSlotCount]{};
  pim::PString notebookNames[pim::ui::kAppSlotCount];
  // Contacts, Tasks and Notes have a filter (filterSlot()); the others show All.
  static constexpr uint8_t kFilterApps = 3;
  static int filterSlot(pim::ui::AppSlot app);
  pim::ui::CategoryFilter categoryFilters[kFilterApps];
  pim::PString categoryNames[kFilterApps];
  pim::PString lastSearch;
  pim::PString clip;
  uint8_t lastSearchRole = 0;
  bool lastSearchOnly = false;
  pim::ui::DueCursor dueCursor;
  int64_t shownTimerEnd = 0;
  int64_t shownLateSnooze = 0;
  pim::ui::EventAlarm eventCursor;
  pim::ui::EventAlarm nextEvent;  // at 0: none before nextEventUntil
  int64_t nextEventUntil = 0;     // how far nextEvent was searched
  uint32_t nextEventVersion = 0;  // the store's contentVersion() then
  char nextEventZone[48] = {};    // the device zone's rule then
  pim::ui::EventCatchUp catchUp;
  uint8_t pinFailures = 0;      // wrong tries in a row
  uint32_t pinLastFailure = 0;  // millis() of the last one
  void savePinWait();           // to RTC memory
  void restorePinWait();        // from it, less the time asleep
  pim::ui::LearnedWords learned;
  bool learnedUnsaved = false;
  unsigned long learnedSavedAt = 0;  // millis()
  // Made on the first suggestion, so a reader who never types pays nothing.
  std::unique_ptr<pim::ui::CommonWords> commonWords;
  std::unique_ptr<Dictionary> dictionary;
  std::string dictionaryName;  // SETTINGS.dictionaryName it was opened for
  bool dictionaryUsable = false;
};

#define PIM_SERVICE PimService::getInstance()

#endif  // CROSSPDA_PIM
