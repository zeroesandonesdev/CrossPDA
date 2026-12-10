#include "PimService.h"

#if CROSSPDA_PIM

#include <Arduino.h>
#include <I18n.h>
#include <Logging.h>
#include <PimNotebookPicker.h>

#include <cstring>
#include <ctime>

#include "activities/RenderLock.h"

namespace {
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

void PimService::begin() {
  const unsigned long start = millis();
  const pim::PimStore::OpenResult result = pimStore.open();
  const unsigned long openMs = millis() - start;
  if (result.log.status == pim::Log::OpenStatus::Failed) {
    LOG_ERR("PIM", "Store open failed after %lu ms", openMs);
    return;
  }
  opened = true;
  LOG_INF("PIM", "Store %s in %lu ms: damaged regions %u, damaged fields %u, purged %u", statusName(result.log.status),
          openMs, static_cast<unsigned>(result.log.damagedRegions), static_cast<unsigned>(result.damagedFields),
          static_cast<unsigned>(result.purged));
  if (result.compacted) {
    LOG_INF("PIM", "Store compacted in %lld ms", static_cast<long long>(result.compactMs));
  }
  pim::ui::PimSettings loaded = pim::ui::loadSettings(pimStore);
  {
    RenderLock lock;
    currentSettings = std::move(loaded);
  }
  if (!pimStore.writable()) {
    LOG_ERR("PIM", "Store is read-only; saves are refused");
    return;
  }
  if (!pimStore.ensureDefaultNotebook(pim::PString(tr(STR_PIM_INBOX)))) {
    LOG_ERR("PIM", "No default notebook");
  }
  backupIfDue();
}

bool PimService::localNow(uint32_t& date, uint32_t& seconds) {
  const int64_t nowMs = clock.nowMs();
  if (nowMs == 0) return false;
  const time_t now = static_cast<time_t>(nowMs / 1000);
  tm local{};
  localtime_r(&now, &local);
  date = static_cast<uint32_t>((local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday);
  seconds = static_cast<uint32_t>(local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec);
  return true;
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
      appearance.firstWeekday == now.firstWeekday && appearance.dateOrder == now.dateOrder) {
    return true;
  }
  if (!opened || !pim::ui::saveAppearance(pimStore, appearance)) return false;
  RenderLock lock;
  currentSettings.appearance = appearance;
  return true;
}

bool PimService::setHome(const pim::ui::HomeSettings& home) {
  if (home.home == currentSettings.home.home && home.pinnedNotebooks == currentSettings.home.pinnedNotebooks) {
    return true;
  }
  if (!opened || !pim::ui::saveHome(pimStore, home)) return false;
  RenderLock lock;
  currentSettings.home = home;
  return true;
}

bool PimService::setNavigation(const pim::ui::NavigationSettings& navigation) {
  const pim::ui::NavigationSettings& now = currentSettings.navigation;
  if (std::memcmp(navigation.actions, now.actions, sizeof(now.actions)) == 0 &&
      navigation.recentNotebooks == now.recentNotebooks) {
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
  if (items.templatesNotebook == currentSettings.items.templatesNotebook) return true;  // unchanged
  if (!opened || !pim::ui::saveItems(pimStore, items)) return false;
  RenderLock lock;
  currentSettings.items = items;
  return true;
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

void PimService::pickTaskCategory(const pim::ui::CategoryFilter& filter) {
  pim::ui::CategoryFilter shown = filter;
  const pim::Tag* tag = nullptr;
  if (filter.kind == pim::ui::CategoryFilter::Kind::Category) {
    tag = opened ? pimStore.tag(filter.tag) : nullptr;
    if (!tag) shown = pim::ui::CategoryFilter{};
  }
  pim::PString name = tag ? tag->name : pim::PString();
  RenderLock lock;
  category = shown;
  categoryName.swap(name);
}

bool PimService::togglePinnedNotebook(const pim::RecordId& notebook) {
  if (!opened || !pimStore.notebook(notebook)) return false;
  pim::ui::HomeSettings home = currentSettings.home;
  pim::ui::dropMissingNotebooks(home.pinnedNotebooks, pimStore);  // frees slots of deleted notebooks
  return pim::ui::togglePinnedNotebook(home.pinnedNotebooks, notebook) && setHome(home);
}

#endif  // CROSSPDA_PIM
