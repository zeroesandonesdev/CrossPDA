#include "PimService.h"

#if CROSSPDA_PIM

#include <Arduino.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimButtons.h>
#include <PimClipboard.h>
#include <PimNotebookPicker.h>
#include <PimReadingLog.h>
#include <PimWakeLock.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <algorithm>
#include <climits>
#include <cstring>

#include "CrossPointSettings.h"
#include "PimDeviceTime.h"
#include "activities/RenderLock.h"
#include "util/Dictionary.h"
#include "util/TaskWatchdog.h"

namespace {
// Lock and PIN wait state (design D16). RTC_NOINIT_ATTR, not RTC_DATA_ATTR:
// RTC_DATA_ATTR is set again at every boot but a deep-sleep wake, while
// RTC_NOINIT_ATTR is kept through a restart or a crash's reset as well, so
// neither ends a PIN wait or skips the lock.
RTC_NOINIT_ATTR pim::ui::LockRtc lockRtc;

// lockRtc, made valid first if it isn't. Armed until a sleep with the store
// open says otherwise, so the next boot checks.
pim::ui::LockRtc& rtcState() {
  if (!pim::ui::validLockRtc(lockRtc)) {
    lockRtc = pim::ui::LockRtc{};
    lockRtc.magic = pim::ui::kLockRtcMagic;
    lockRtc.armed = 1;
  }
  return lockRtc;
}

const char* statusName(pim::Log::OpenStatus status) {
  switch (status) {
    case pim::Log::OpenStatus::Ok:
      return "opened";
    case pim::Log::OpenStatus::Created:
      return "created";
    case pim::Log::OpenStatus::ReadOnlyNewer:
      return "read-only (newer format)";
    case pim::Log::OpenStatus::Failed:
      break;
  }
  return "failed";
}
}  // namespace

PimService::PimService() : pimStore(fs, clock, random) {}
PimService::~PimService() = default;

// Made once with the service (a semaphore of about 80 bytes, never freed).
PimService::RtosStoreLock::RtosStoreLock() : handle(xSemaphoreCreateRecursiveMutex()) {
  if (handle == nullptr) LOG_ERR("PIM", "Store lock not made");
}

bool PimService::RtosStoreLock::take(const uint32_t waitMs) {
  if (handle == nullptr) return true;  // no worker can start without heap either
  const TickType_t ticks = waitMs == UINT32_MAX ? portMAX_DELAY : pdMS_TO_TICKS(waitMs);
  return xSemaphoreTakeRecursive(static_cast<SemaphoreHandle_t>(handle), ticks) == pdTRUE;
}

void PimService::RtosStoreLock::give() {
  if (handle != nullptr) xSemaphoreGiveRecursive(static_cast<SemaphoreHandle_t>(handle));
}

PimService::LoopPass::LoopPass() {
  PimService& service = getInstance();
  if (service.syncHeld()) return;  // a foreground worker has the store; the loop leaves it alone
  held = service.gate.lock().take(UINT32_MAX);
  wasOpen = service.opened;
  versionAtStart = service.pimStore.contentVersion();
  ownAtStart = service.pimStore.ownVersion();
}

void PimService::LoopPass::release() {
  if (!held) return;
  PimService& service = getInstance();
  // Only the loop task writes the store while it holds the gate, so an item
  // written in between is the user's (or a screen's) edit: this copy's own
  // version and the item content both moved (setPrivateShown moves only the
  // content count; settings writes only the own version).
  if (wasOpen && service.pimStore.contentVersion() != versionAtStart && service.pimStore.ownVersion() != ownAtStart) {
    service.lastEdit = millis();
    service.gate.noteEdit();
  }
  service.gate.lock().give();
  held = false;
  taskYIELD();  // a worker waiting for the gate runs before the next pass takes it
}

void PimService::checkStoreChanges() {
  if (syncHold.load()) return;
  const uint32_t changes = gate.changes();
  if (changes == seenChanges) return;
  seenChanges = changes;
  const unsigned long start = millis();
  reloadAfterStoreChange(true);
  ++rowsVersion;
  LOG_INF("PIM", "Reloaded after a sync in %lu ms", millis() - start);
}

void PimService::begin(const bool backupLater) {
  const unsigned long start = millis();
  const pim::PimStore::OpenResult result = pimStore.open();
  const unsigned long openMs = millis() - start;
  if (result.log.status == pim::Log::OpenStatus::Failed) {
    LOG_ERR("PIM", "Store open failed after %lu ms", openMs);
    return;
  }
  LOG_INF("PIM", "Store %s in %lu ms: damaged regions %u, damaged fields %u, purged %u", statusName(result.log.status),
          openMs, static_cast<unsigned>(result.log.damagedRegions), static_cast<unsigned>(result.damagedFields),
          static_cast<unsigned>(result.purged));
  if (result.compacted) {
    LOG_INF("PIM", "Store compacted in %lld ms", static_cast<long long>(result.compactMs));
  }
  pim::ui::PimSettings loaded = pim::ui::loadSettings(pimStore);
  {
    // Together: the render task's readingBarTop() reads both.
    RenderLock lock;
    currentSettings = std::move(loaded);
    opened = true;
  }
  // Alarms are checked from now; a snooze already past rings late
  // (PimScreen::checkClockDue).
  dueCursor = pim::ui::DueCursor{clock.nowMs(), INT_MAX};
  eventCursor = pim::ui::eventCursorAt(clock.nowMs());
  nextEventUntil = 0;
  updateClockMark();
  setPrivateShown(false);  // hidden if a PIN is set
  restorePinWait();
  pim::ui::loadLearnedWords(pimStore, learned);
  pimStore.setSaveHooks([this](const pim::Item* before, const pim::Item& after) { learnFrom(before, after); },
                        [this](const pim::PString& before, const pim::PString& after) { learnName(before, after); });
  if (!pimStore.writable()) {
    LOG_ERR("PIM", "Store is read-only; saves are refused");
    return;
  }
  if (!pimStore.ensureDefaultNotebook(pim::PString(tr(STR_PIM_INBOX)))) {
    LOG_ERR("PIM", "No default notebook");
  }
  tidyDue = true;
  if (backupLater) {
    backupPending = true;
  } else {
    backupIfDue();
  }
}

void PimService::reloadAfterStoreChange(const bool keepLearnedWords) {
  if (!opened) return;
  pim::ui::PimSettings loaded = pim::ui::loadSettings(pimStore);
  {
    RenderLock lock;
    currentSettings = std::move(loaded);
  }
  commonWords.reset();  // the word list setting may have changed
  if (!keepLearnedWords || !learnedUnsaved) {
    pim::ui::loadLearnedWords(pimStore, learned);
    learnedUnsaved = false;
  }
  // Cached searches and cursors would ring or write from old values.
  nextEventUntil = 0;
  const int64_t now = clock.nowMs();
  if (now > 0) resetCursorsIfAhead(now);
  updateClockMark();
  setPrivateShown(pimStore.privateShown());  // a new PIN hid them; the mark follows
  rtcState().armed = lockArmed() ? 1 : 0;
  if (pimStore.writable() && !pimStore.ensureDefaultNotebook(pim::PString(tr(STR_PIM_INBOX)))) {
    LOG_ERR("PIM", "No default notebook");
  }
  tidyDue = true;  // a sync or restore can bring back mixed items
}

bool PimService::tidyIfDue(void (*showWait)()) {
  if (!tidyDue || !opened || syncHold.load()) return false;
  tidyDue = false;
  if (!pimStore.writable()) return false;
  const unsigned long start = millis();
  // In PSRAM: 17 bytes a step, allocated once at its size and freed on
  // return; empty once the store is tidy.
  const pim::PVector<pim::PimStore::TidyStep> work = pimStore.tidyWork();
  if (work.empty()) return false;
  if (tidyRuns >= kTidyTries) {
    LOG_ERR("PIM", "Tasks tidy: %u steps left for the next open", static_cast<unsigned>(work.size()));
    return false;
  }
  ++tidyRuns;
  if (work.size() > kTidyWaitSteps && showWait != nullptr) showWait();
  // A split rewrites items: a backup first, whatever the 7-day rule says,
  // once a boot. An update backup (the tidy follows an update), so it never
  // shares a name with this boot's regular one.
  if (work.front().kind == pim::PimStore::TidyStep::Split && !tidyBackedUp) {
    uint32_t date = 0;
    uint32_t seconds = 0;
    if (!localNow(date, seconds) || !pimStore.backupNow(date, seconds, pim::PimStore::BackupKind::BeforeUpdate)) {
      LOG_ERR("PIM", "Tasks tidy waits for the next open: no backup (clock not set, or the write failed)");
      return work.size() > kTidyWaitSteps;  // the wait screen is replaced
    }
    tidyBackedUp = true;
    LOG_INF("PIM", "Backup before the tasks tidy took %lu ms", millis() - start);
  }
  uint32_t failed = 0;
  unsigned long yieldedAt = millis();
  for (const pim::PimStore::TidyStep& step : work) {
    // Recursive: the loop pass holds it already. Taken per step so the
    // gate's rule (no store write without it) holds here too.
    gate.lock().take(UINT32_MAX);
    if (!pimStore.tidyStep(step)) ++failed;
    gate.lock().give();
    resetTaskWatchdogIfSubscribed();
    if (millis() - yieldedAt > 500) {
      delay(1);  // a long run still lets the idle task run
      yieldedAt = millis();
    }
  }
  LOG_INF("PIM", "Tasks tidy: %u steps in %lu ms, %u failed", static_cast<unsigned>(work.size()), millis() - start,
          static_cast<unsigned>(failed));
  if (failed != 0) {
    LOG_ERR("PIM", "Tasks tidy: %u items not tidied, tried again", static_cast<unsigned>(failed));
    tidyDue = true;
  }
  ++rowsVersion;
  return true;
}

void PimService::runPendingBackup() {
  if (!backupPending || syncHold.load()) return;  // kept for after the sync
  backupPending = false;
  backupIfDue();
}

bool PimService::localNow(uint32_t& date, uint32_t& seconds) {
  const int64_t nowMs = clock.nowMs();
  if (nowMs == 0) return false;
  localTime(nowMs, date, seconds);
  return true;
}

void PimService::localTime(const int64_t ms, uint32_t& date, uint32_t& seconds) {
  pim_time::DeviceLocalTime().zoneTime().splitSeconds(ms, date, seconds);
}

void PimService::bookOpened(const std::string& path, const std::string& title) {
  const int64_t nowMs = clock.nowMs();
  if (nowMs == 0) return;
  if (!pim::ui::recordReading(fs, nowMs, path.c_str(), title.c_str())) LOG_ERR("PIM", "Reading log not written");
}

void PimService::backupIfDue() {
  // Backup names and the 7-day rule use the local date, so wait for a trusted clock.
  uint32_t date = 0;
  uint32_t seconds = 0;
  if (!localNow(date, seconds)) {
    LOG_INF("PIM", "Backup check skipped: clock not set");
    return;
  }
  const unsigned long start = millis();
  if (!pimStore.backupIfDue(date, seconds)) {
    LOG_ERR("PIM", "Backup failed");
    return;
  }
  LOG_INF("PIM", "Backup check took %lu ms", millis() - start);
}

const char* PimService::backupBeforeUpdate() {
  // A store this firmware can't write hasn't changed, and a read-only store
  // (newer format) must not block the update that can read it.
  if (!opened || !pimStore.writable()) {
    LOG_ERR("PIM", "Store not open or not writable; installing without a backup");
    return nullptr;
  }
  saveLearnedWordsNow();  // so the backup has them
  uint32_t date = 0;
  uint32_t seconds = 0;
  if (!localNow(date, seconds)) {
    LOG_ERR("PIM", "Backup before update refused: clock not set");
    return tr(STR_PIM_UPDATE_CLOCK_NOT_SET);
  }
  const unsigned long start = millis();
  if (!pimStore.backupNow(date, seconds, pim::PimStore::BackupKind::BeforeUpdate)) {
    LOG_ERR("PIM", "Backup before update failed");
    return tr(STR_PIM_UPDATE_BACKUP_FAILED);
  }
  LOG_INF("PIM", "Backup before update took %lu ms", millis() - start);
  return nullptr;
}

bool PimService::setAppearance(const pim::ui::AppearanceSettings& appearance) {
  const pim::ui::AppearanceSettings& now = currentSettings.appearance;
  // Each save appends a record, so skip saves that change nothing.
  if (appearance.density == now.density && appearance.fullRefresh == now.fullRefresh &&
      appearance.refreshEveryN == now.refreshEveryN && appearance.clock24h == now.clock24h &&
      appearance.firstWeekday == now.firstWeekday && appearance.dateOrder == now.dateOrder &&
      appearance.readingBarTop == now.readingBarTop) {
    return true;
  }
  if (!opened || !pim::ui::saveAppearance(pimStore, appearance)) return false;
  RenderLock lock;
  currentSettings.appearance = appearance;
  return true;
}

bool PimService::setHome(const pim::ui::HomeSettings& home) {
  const pim::ui::HomeSettings& now = currentSettings.home;
  if (home.pinnedNotebooks == now.pinnedNotebooks && pim::ui::sameTimelineSettings(home.timeline, now.timeline) &&
      pim::ui::sameWidgetSettings(home.widgets, now.widgets)) {
    return true;
  }
  if (!opened || !pim::ui::saveHome(pimStore, home)) return false;
  RenderLock lock;
  currentSettings.home = home;
  return true;
}

bool PimService::setNavigation(const pim::ui::NavigationSettings& navigation) {
  const pim::ui::NavigationSettings& now = currentSettings.navigation;
  if (pim::ui::sameButtonSettings(navigation, now) && navigation.recentNotebooks == now.recentNotebooks &&
      pim::ui::sameLauncherOrder(navigation.launcher, now.launcher)) {
    return true;  // each save appends a record, so skip saves that change nothing
  }
  if (!opened || !pim::ui::saveNavigation(pimStore, navigation)) return false;
  RenderLock lock;
  currentSettings.navigation = navigation;
  return true;
}

bool PimService::setCalendar(const pim::ui::CalendarSettings& calendar) {
  if (pim::ui::sameCalendarSettings(calendar, currentSettings.calendar)) {
    return true;  // unchanged: don't save, as each save appends a record
  }
  if (!opened || !pim::ui::saveCalendar(pimStore, calendar)) return false;
  RenderLock lock;
  currentSettings.calendar = calendar;
  return true;
}

bool PimService::setItems(const pim::ui::ItemSettings& items) {
  if (items.highlightsToNotebook == currentSettings.items.highlightsToNotebook &&
      items.highlightPerBook == currentSettings.items.highlightPerBook &&
      items.highlightNotebook == currentSettings.items.highlightNotebook &&
      items.libraryCovers == currentSettings.items.libraryCovers) {
    return true;  // unchanged
  }
  if (!opened || !pim::ui::saveItems(pimStore, items)) return false;
  RenderLock lock;
  currentSettings.items = items;
  return true;
}

bool PimService::setSync(const pim::ui::SyncSettings& sync) {
  if (!opened || syncHeld() || !pim::ui::saveSync(pimStore, sync)) return false;
  RenderLock lock;
  currentSettings.sync = sync;
  return true;
}

bool PimService::setWeather(const pim::ui::WeatherSettings& weather) {
  if (!opened || !pim::ui::saveWeather(pimStore, weather)) return false;
  {
    RenderLock lock;
    currentSettings.weather = weather;
  }
  // Weather off waits for no network.
  if (weather.source == pim::ui::WeatherSource::Off) setStatusMark(pim::ui::StatusMark::Offline, false);
  return true;
}

// Both refuse while a sync holds the store (a popup's Snooze between Wait for
// computer sessions); callers log and keep the old state.
bool PimService::setClock(const pim::ui::ClockSettings& clockSettings) {
  if (!opened || syncHeld() || !pim::ui::saveClock(pimStore, clockSettings)) return false;
  {
    RenderLock lock;
    currentSettings.clock = clockSettings;
  }
  updateClockMark();
  return true;
}

bool PimService::setClockState(const pim::ui::ClockState& state) {
  if (!opened || syncHeld() || !pim::ui::saveClockState(pimStore, state)) return false;
  {
    RenderLock lock;
    currentSettings.clockState = state;
  }
  updateClockMark();
  return true;
}

namespace {
constexpr int64_t kEventSearchMs = 24 * 3600 * 1000LL;
constexpr int64_t kHeldRecheckMs = 60 * 1000LL;  // nextWake while a sync still runs
}  // namespace

void PimService::seedCursors(const int64_t fromMs) {
  const int64_t nowMs = clock.nowMs();
  if (fromMs <= 0 || nowMs <= 0 || fromMs > nowMs) return;
  dueCursor = pim::ui::DueCursor{fromMs, INT_MAX};
  eventCursor = pim::ui::eventCursorAt(fromMs);
  catchUp = pim::ui::EventCatchUp{nowMs, 0};
  nextEventUntil = 0;
}

void PimService::resetCursorsIfAhead(const int64_t nowMs) {
  if (dueCursor.at <= 0 || dueCursor.at > nowMs) dueCursor = pim::ui::DueCursor{nowMs, INT_MAX};
  if (eventCursor.at <= 0 || eventCursor.at > nowMs) {
    eventCursor = pim::ui::eventCursorAt(nowMs);
    nextEventUntil = 0;
  }
}

const pim::ui::EventAlarm* PimService::dueEventAlarm(const int64_t nowMs) {
  if (!opened || nowMs <= 0) return nullptr;
  resetCursorsIfAhead(nowMs);
  char zone[sizeof(nextEventZone)];
  pim_time::deviceRule(zone, sizeof(zone));
  const bool stale = nextEventUntil == 0 || nowMs > nextEventUntil || nextEventVersion != pimStore.contentVersion() ||
                     std::strcmp(zone, nextEventZone) != 0 || (nextEvent.at != 0 && !(eventCursor < nextEvent));
  if (stale) {
    const unsigned long start = millis();
    const pim_time::DeviceLocalTime device;
    nextEventUntil = nowMs + kEventSearchMs;
    nextEvent = pim::ui::nextEventAlarm(pimStore, device, pim_time::tableRule, eventCursor, catchUp, nextEventUntil);
    nextEventVersion = pimStore.contentVersion();
    std::memcpy(nextEventZone, zone, sizeof(zone));
    LOG_DBG("PIM", "Next event alarm searched in %lu ms", millis() - start);
  }
  if (nextEvent.at != 0 && nextEvent.at <= nowMs) return &nextEvent;
  // Nothing due up to now, so nothing before now is left to show.
  if (eventCursor.at < nowMs) eventCursor = pim::ui::eventCursorAt(nowMs);
  return nullptr;
}

void PimService::eventAlarmShown(const pim::ui::EventAlarm& shown) {
  if (shown.at < catchUp.until && catchUp.shown < UINT8_MAX) ++catchUp.shown;
  eventCursor = shown;
}

pim::ui::WakeTarget PimService::nextWake() {
  if (!opened) return pim::ui::WakeTarget{};
  const int64_t nowMs = clock.nowMs();
  if (nowMs <= 0) return pim::ui::WakeTarget{};
  if (syncHold.load()) {
    // A foreground sync worker that did not stop still holds the store (it
    // skips the gate) and may write it, so it is not read now. Deep sleep
    // ends the worker; the recheck wake then works out the alarms from the
    // store as the worker left it. (A background worker can't write while
    // the sleep path holds the gate.)
    LOG_ERR("PIM", "Sync still holds the store: recheck wake in %lld s", static_cast<long long>(kHeldRecheckMs / 1000));
    return pim::ui::WakeTarget{nowMs + kHeldRecheckMs, false};
  }
  const unsigned long start = millis();
  const pim_time::DeviceLocalTime device;
  resetCursorsIfAhead(nowMs);
  const pim::ui::WakeTarget target =
      pim::ui::nextWake(&pimStore, currentSettings.clock, currentSettings.clockState, shownTimerEnd, device,
                        pim_time::tableRule, dueCursor, eventCursor, nowMs);
  LOG_INF("PIM", "Next wake in %lld s (%s), worked out in %lu ms", static_cast<long long>((target.at - nowMs) / 1000),
          target.notify ? "due" : "recheck", millis() - start);
  return target;
}

void PimService::updateClockMark() {
  setStatusMark(pim::ui::StatusMark::Alarm, pim::ui::clockMarkShown(currentSettings.clock, currentSettings.clockState));
}

bool PimService::setTyping(const pim::ui::TypingSettings& typing) {
  if (!opened || !pim::ui::saveTyping(pimStore, typing)) return false;
  if (typing.wordList != currentSettings.typing.wordList) commonWords.reset();  // another file
  {
    RenderLock lock;
    currentSettings.typing = typing;
  }
  // At once, not at the next sleep: a restart before it must still lock.
  rtcState().armed = lockArmed() ? 1 : 0;
  return true;
}

// No PIN: private records are always shown (owner, 2026-12-12); the mark
// shows only while a PIN guards them and they are shown.
void PimService::setPrivateShown(const bool shown) {
  const bool show = shown || !pinSet();
  {
    RenderLock lock;  // screens read it on the render task
    pimStore.setPrivateShown(show);
  }
  setStatusMark(pim::ui::StatusMark::Private, show && pinSet());
  if (!show) clearClipboard();  // it may hold private text
}

bool PimService::checkPin(const char* pin, const size_t length) {
  if (!pinSet() || pinWaitMs() > 0) return false;
  const unsigned long start = millis();
  // An unreadable PIN (a set but unread PinHash) matches nothing.
  const bool right = pim::ui::checkPin(currentSettings.typing.pin, pin, length);
  LOG_INF("PIM", "PIN checked in %lu ms", millis() - start);
  if (right) {
    pinFailures = 0;
  } else {
    if (pinFailures < UINT8_MAX) ++pinFailures;
    pinLastFailure = static_cast<uint32_t>(millis());
  }
  savePinWait();
  return right;
}

uint32_t PimService::pinWaitMs() const {
  return pim::ui::pinWaitLeftMs(pinFailures, pinLastFailure, static_cast<uint32_t>(millis()));
}

void PimService::savePinWait() {
  pim::ui::LockRtc& rtc = rtcState();
  rtc.pinFailures = pinFailures;
  rtc.pinWaitLeftMs = pinWaitMs();
  rtc.savedAtMs = std::max<int64_t>(clock.nowMs(), 0);
}

void PimService::restorePinWait() {
  pim::ui::PinWait wait;
  if (!pim::ui::restorePinWait(lockRtc, clock.nowMs(), static_cast<uint32_t>(millis()), wait)) return;
  pinFailures = wait.failures;
  pinLastFailure = wait.lastFailureMs;
}

bool PimService::lockMayBeDue(const bool sleepWake, const bool silentReboot) {
  return pim::ui::lockMayBeDue(lockRtc, sleepWake, silentReboot);
}

bool PimService::lockDueAtWake() {
  const bool due = pim::ui::lockDueNow(lockRtc, currentSettings.typing, opened, clock.nowMs());
  // A PIN no longer readable can't keep notices hidden. A closed store
  // keeps the flag for the next boot.
  if (!due && opened && pim::ui::validLockRtc(lockRtc)) lockRtc.locked = 0;
  return due;
}

void PimService::setLocked(const bool locked) { rtcState().locked = locked ? 1 : 0; }

bool PimService::locked() { return pim::ui::validLockRtc(lockRtc) && lockRtc.locked != 0; }

void PimService::setClipboard(const char* text, const size_t length) {
  // A new string, so a long copy's block is freed when a short one replaces it.
  pim::PString(text, pim::ui::utf8Cut(text, length, pim::ui::kClipboardMax)).swap(clip);
}

void PimService::noteSleep() {
  clearClipboard();
  pim::ui::LockRtc& rtc = rtcState();  // a new record is armed, so the wake checks
  // With the store closed (after a panic, say) the settings and the wrong
  // tries weren't read, so the rest of what was saved stays.
  if (!opened) return;
  rtc.armed = lockArmed() ? 1 : 0;
  savePinWait();  // the sleep start, as savedAtMs
}

bool PimService::setPin(const char* pin, const size_t length) {
  if (!opened || !pim::ui::validPin(pin, length)) return false;
  uint8_t salt[pim::ui::kPinSaltSize];
  random.fill(salt, sizeof(salt));
  pim::ui::PinHash hash;
  const unsigned long start = millis();
  const bool made = pim::ui::makePinHash(pin, length, salt, hash);
  LOG_INF("PIM", "PIN hashed in %lu ms", millis() - start);
  if (!made) return false;
  pim::ui::TypingSettings typing = currentSettings.typing;
  typing.replacePin(hash);
  if (!setTyping(typing)) return false;
  setPrivateShown(false);  // a new PIN hides private records
  return true;
}

bool PimService::removePin() {
  pim::ui::TypingSettings typing = currentSettings.typing;
  typing.replacePin(pim::ui::PinHash{});
  if (!setTyping(typing)) return false;
  setPrivateShown(true);
  return true;
}

namespace {
constexpr unsigned long kLearnedSaveEveryMs = 5 * 60 * 1000;
}

void PimService::learnFrom(const pim::Item* before, const pim::Item& after) {
  if (pim::ui::learnFromItem(learned, before, after)) learnedWordsChanged();
}

void PimService::learnName(const pim::PString& before, const pim::PString& after) {
  if (learned.learn(before.data(), before.size(), after.data(), after.size())) learnedWordsChanged();
}

// Each write appends the whole list to the log, so a burst of saves writes it once.
void PimService::learnedWordsChanged() {
  learnedUnsaved = true;
  if (millis() - learnedSavedAt >= kLearnedSaveEveryMs) saveLearnedWordsNow();
}

void PimService::saveLearnedWordsNow() {
  if (!learnedUnsaved || !opened || syncHold.load()) return;
  learnedSavedAt = millis();
  if (pim::ui::saveLearnedWords(pimStore, learned)) {
    learnedUnsaved = false;
  } else {
    LOG_ERR("PIM", "Learned words not saved");
  }
}

bool PimService::forgetWord(const char* word, const size_t length) {
  if (!opened || !learned.remove(word, length)) return false;
  learnedUnsaved = true;
  saveLearnedWordsNow();
  return !learnedUnsaved;
}

void PimService::recheckWordSources() {
  commonWords.reset();
  dictionaryName.clear();  // opened again on the next suggestion
}

namespace {

constexpr const char* kWordsDir = "/CrossPDA/words";
constexpr size_t kHeadwordScan = 48;  // .idx entries read per suggestion
constexpr size_t kHeadwordsKept = 12;

struct Headwords {
  pim::PString words[kHeadwordsKept];
  size_t count = 0;
};

bool takeHeadword(const char* headword, void* ctx) {
  auto& found = *static_cast<Headwords*>(ctx);
  const size_t n = strlen(headword);
  bool word = n > 0 && n <= pim::ui::kWordMax;
  for (size_t i = 0; i < n && word; ++i) {
    const char c = headword[i];
    word = (pim::ui::isWordChar(c) && !(c >= '0' && c <= '9')) || c == '\'';
  }
  if (word) found.words[found.count++].assign(headword, n);  // phrases and symbols are skipped
  return found.count < kHeadwordsKept;
}

class ListNames final : public pim::DirSink {
 public:
  explicit ListNames(pim::PVector<pim::PString>& names) : names(names) {}
  void onEntry(const char* name, const bool isDirectory) override {
    const size_t n = strlen(name);
    if (isDirectory || n <= 4 || strcmp(name + n - 4, ".txt") != 0) return;
    if (!pim::ui::validWordListName(name, n - 4)) return;
    if (strcmp(name, "LICENSES.txt") == 0) return;  // a valid name, but not a list
    names.emplace_back(name, n - 4);
  }
  pim::PVector<pim::PString>& names;
};

}  // namespace

void PimService::wordLists(pim::PVector<pim::PString>& names) {
  names.clear();
  ListNames sink(names);
  fs.listDir(kWordsDir, sink);
  std::sort(names.begin(), names.end());
}

// StarDict headwords have no frequency, so shorter ones come first (D12).
size_t PimService::dictionaryWords(const char* typed, const size_t length, pim::PString* out) {
  if (SETTINGS.dictionaryName[0] == '\0') return 0;
  if (!dictionary || dictionaryName != SETTINGS.dictionaryName) {
    dictionaryName = SETTINGS.dictionaryName;
    if (!dictionary) dictionary = makeUniqueNoThrow<Dictionary>();
    if (!dictionary) return 0;
    // An index still to be built is left to the reader: typing never waits for it.
    dictionaryUsable = dictionary->open(dictionaryName.c_str()) && !dictionary->needsIndex();
  }
  if (!dictionaryUsable) return 0;
  char prefix[pim::ui::kWordMax + 1];
  const size_t n = std::min(length, pim::ui::kWordMax);
  memcpy(prefix, typed, n);
  prefix[n] = '\0';
  Headwords found;
  dictionary->forEachHeadwordWithPrefix(prefix, kHeadwordScan, takeHeadword, &found);
  std::stable_sort(found.words, found.words + found.count,
                   [](const pim::PString& a, const pim::PString& b) { return a.size() < b.size(); });
  const size_t count = std::min(found.count, pim::ui::kSuggestions);
  for (size_t i = 0; i < count; ++i) out[i] = std::move(found.words[i]);
  return count;
}

size_t PimService::suggest(const char* typed, const size_t length, pim::PString* out) {
  if (!opened || length < pim::ui::kSuggestFromBytes || length > pim::ui::kWordMax) return 0;
  pim::PString fromLearned[pim::ui::kSuggestions];
  pim::PString fromList[pim::ui::kSuggestions];
  pim::PString fromDictionary[pim::ui::kSuggestions];
  const size_t a = learned.suggest(typed, length, fromLearned, pim::ui::kSuggestions);
  if (!commonWords) {
    char path[64];
    snprintf(path, sizeof(path), "%s/%s.txt", kWordsDir, currentSettings.typing.wordList.c_str());
    commonWords = makeUniqueNoThrow<pim::ui::CommonWords>(fs, path);
  }
  const size_t b = !commonWords ? 0 : commonWords->suggest(typed, length, fromList, pim::ui::kSuggestions);
  const size_t merged = pim::ui::mergeSuggestions(typed, length, fromLearned, a, fromList, b, nullptr, 0, out);
  if (merged == pim::ui::kSuggestions) return merged;  // the dictionary only fills gaps
  const size_t c = dictionaryWords(typed, length, fromDictionary);
  return pim::ui::mergeSuggestions(typed, length, fromLearned, a, fromList, b, fromDictionary, c, out);
}

const pim::RecordId& PimService::currentNotebook(const pim::ui::AppSlot app) const {
  return notebooks[static_cast<uint8_t>(app)];
}

const pim::PString& PimService::currentNotebookName(const pim::ui::AppSlot app) const {
  return notebookNames[static_cast<uint8_t>(app)];
}

void PimService::pickNotebook(const pim::ui::AppSlot app, const pim::RecordId& notebook) {
  const pim::Notebook* found = opened ? pimStore.notebook(notebook) : nullptr;
  const pim::RecordId shown = found ? notebook : pim::RecordId{};
  pim::PString name = found ? found->name : pim::PString();
  {
    RenderLock lock;
    notebooks[static_cast<uint8_t>(app)] = shown;
    notebookNames[static_cast<uint8_t>(app)] = std::move(name);
  }
  if (!found) return;
  pim::ui::NavigationSettings navigation = currentSettings.navigation;
  pim::ui::dropMissingNotebooks(navigation.recentNotebooks, pimStore);
  pim::ui::notePickedNotebook(navigation.recentNotebooks, shown);
  if (navigation.recentNotebooks != currentSettings.navigation.recentNotebooks) setNavigation(navigation);
}

int PimService::filterSlot(const pim::ui::AppSlot app) {
  switch (app) {
    case pim::ui::AppSlot::Contacts:
      return 0;
    case pim::ui::AppSlot::Tasks:
      return 1;
    case pim::ui::AppSlot::Notes:
      return 2;
    default:
      return -1;
  }
}

namespace {
const pim::ui::CategoryFilter kShowAll{};
const pim::PString kNoName;
}  // namespace

const pim::ui::CategoryFilter& PimService::categoryFilter(const pim::ui::AppSlot app) const {
  const int slot = filterSlot(app);
  return slot < 0 ? kShowAll : categoryFilters[slot];
}

const pim::PString& PimService::categoryFilterName(const pim::ui::AppSlot app) const {
  const int slot = filterSlot(app);
  return slot < 0 ? kNoName : categoryNames[slot];
}

void PimService::dropMissingCategory(const pim::ui::AppSlot app) {
  const pim::ui::CategoryFilter& shown = categoryFilter(app);
  if (shown.kind == pim::ui::CategoryFilter::Kind::Category && (!opened || !pimStore.tag(shown.tag))) {
    pickCategory(app, pim::ui::CategoryFilter{});
  }
}

void PimService::pickCategory(const pim::ui::AppSlot app, const pim::ui::CategoryFilter& filter) {
  const int slot = filterSlot(app);
  if (slot < 0) return;
  pim::ui::CategoryFilter shown = filter;
  const pim::Tag* tag = nullptr;
  if (filter.kind == pim::ui::CategoryFilter::Kind::Category) {
    tag = opened ? pimStore.tag(filter.tag) : nullptr;
    if (!tag) shown = pim::ui::CategoryFilter{};
  }
  pim::PString name = tag ? tag->name : pim::PString();
  RenderLock lock;
  categoryFilters[slot] = shown;
  categoryNames[slot].swap(name);
}

bool PimService::togglePinnedNotebook(const pim::RecordId& notebook) {
  if (!opened || !pimStore.notebook(notebook)) return false;
  pim::ui::HomeSettings home = currentSettings.home;
  pim::ui::dropMissingNotebooks(home.pinnedNotebooks, pimStore);  // frees slots of deleted notebooks
  return pim::ui::togglePinnedNotebook(home.pinnedNotebooks, notebook) && setHome(home);
}

#endif  // CROSSPDA_PIM
