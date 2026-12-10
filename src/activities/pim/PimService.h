#pragma once

#if CROSSPDA_PIM

#include <PimCategories.h>
#include <PimDevice.h>
#include <PimHistory.h>
#include <PimList.h>
#include <PimRefreshPolicy.h>
#include <PimSdFileSystem.h>
#include <PimSettings.h>
#include <PimStatusStrip.h>
#include <PimStore.h>

#include <atomic>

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
  void begin();
  // Before a firmware install (spec firmware-updates): writes a backup.
  // Returns nullptr to go ahead, or the message to show when the install must
  // stop (backup failed, or clock not set). A store that isn't open or isn't
  // writable is skipped and the install proceeds, so an update can still fix it.
  const char* backupBeforeUpdate();
  bool isOpen() const { return opened; }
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
  bool setHome(const pim::ui::HomeSettings& home);
  bool setNavigation(const pim::ui::NavigationSettings& navigation);
  bool setCalendar(const pim::ui::CalendarSettings& calendar);
  bool setItems(const pim::ui::ItemSettings& items);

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
  // UTC ms since 1970, 0 while the clock is not trusted. Any task.
  int64_t nowMs() { return clock.nowMs(); }

  // The Tasks list's category filter (design D28), kept in RAM like the
  // notebooks, and the shown category's name. The render task may read the
  // name under RenderLock; pickTaskCategory() changes both under it. A
  // category that no longer exists shows All. Loop task.
  const pim::ui::CategoryFilter& taskCategory() const { return category; }
  const pim::PString& taskCategoryName() const { return categoryName; }
  void pickTaskCategory(const pim::ui::CategoryFilter& filter);

  // The Tasks list's Show... choices, kept in RAM like the notebooks.
  // Loop task only.
  pim::ui::TaskShow taskShow = pim::ui::TaskShow::Open;
  pim::ui::TaskSort taskSort = pim::ui::TaskSort::Priority;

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
  // the results screen (design D34). Loop task only.
  pim::PString& searchQuery() { return lastSearch; }
  uint8_t& searchFirstRole() { return lastSearchRole; }

 private:
  PimService() : pimStore(fs, clock, random) {}
  void backupIfDue();

  // Declared before pimStore, which keeps references to them.
  pim::SdFileSystem fs;
  pim::TrustedWallClock clock;
  pim::EspRandomSource random;
  pim::PimStore pimStore;
  pim::ui::PimSettings currentSettings;
  bool opened = false;
  std::atomic<uint8_t> marks{0};
  pim::ui::RefreshPolicy policy;
  pim::ui::ScreenHistory screenHistory;
  pim::RecordId notebooks[pim::ui::kAppSlotCount]{};
  pim::PString notebookNames[pim::ui::kAppSlotCount];
  pim::ui::CategoryFilter category;
  pim::PString categoryName;
  pim::PString lastSearch;
  uint8_t lastSearchRole = 0;
};

#define PIM_SERVICE PimService::getInstance()

#endif  // CROSSPDA_PIM
