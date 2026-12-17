#pragma once

#if CROSSPDA_PIM

#include <PimSettingsRows.h>

#include <atomic>

#include "PimScreen.h"
#include "activities/settings/SettingsActivity.h"

// One of CrossPoint's settings sections (or a Controls group) in the
// organiser's look (design D37). The rows and what a tap does come from
// SettingsRows, shared with CrossPoint's SettingsActivity; popups are the
// frame's, and sub-screens open over this one in the organiser's look
// (design D40). System and Controls also list the organiser rows that
// belong there; the Power button and Screen gestures rows offer the
// owner's shorter lists (D40), set in CrossPoint's settings as before.
//
// SettingsRows replaces its rows on the loop task while the render task may
// draw, so the render task draws from a copy refreshed by loop(). Its popups
// open without RenderLock, as in SettingsActivity; `active` is set last.
class SettingsSectionScreen final : public PimScreen, private SettingsRows::Host {
 public:
  SettingsSectionScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, SettingsSection section,
                        ControlsGroup group);
  // A section's name in the Settings tree (design D40: Display is "Device display").
  static const char* sectionTitle(SettingsSection section);
  void loop() override;
  // Marks the copy stale; loop() refreshes it, then redraws (never at once).
  void requestUpdate(bool immediate = false) override;

 protected:
  const char* title() const override { return heading; }
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  uint8_t actionCount() const override { return pageCount > 1 ? 2 : 0; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override { return index == 0 ? page > 0 : page + 1 < pageCount; }
  void onAction(uint8_t index) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;

 private:
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;
  static constexpr size_t kMaxRows = 32;
  // With the frame's 10 tap areas, 26 of the 36.
  static constexpr uint8_t kMaxRowsPerPage = 16;
  static constexpr size_t kValueSize = 40;
  struct Row {
    const char* label = "";
    char value[kValueSize] = "";
    int16_t source = -1;  // index into SettingsRows::rows(), or -1: `organiser`
    pim::ui::SettingRow organiser{};
    // A CrossPoint row whose choices are the owner's shorter list (D40).
    uint8_t limited = 0;
  };

  // SettingsRows::Host
  void startSettingsChild(std::unique_ptr<Activity>&& activity, ActivityResultHandler resultHandler) override;
  void openControlsGroup(ControlsGroup group) override;
  void settingsRowsRebuilt() override {
    rowsChanged = true;
    stale = true;
  }
  void settingsNeedRedraw() override { stale = true; }
  void settingsThemeChanged() override { resetUi(); }

  // Loop task, no lock held: copies the rows for the render task.
  void copyRows();
  // Under RenderLock: appends a row to `shown` if there is room.
  void addCrossPointRow(size_t index, const SettingInfo& setting);
  void addOrganiserRow(pim::ui::SettingRow row);
  void openOrganiserRow(pim::ui::SettingRow row);
  // The Power button and Screen gestures rows' D40 choices (`limited`).
  void openLimitedRow(const SettingInfo& setting, uint8_t limited);
  void turnPage(int delta);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);

  SettingsSection section;
  ControlsGroup group;
  SettingsRows rows;
  uint8_t rowsPerPage = 1;
  std::atomic<bool> stale{true};
  std::atomic<bool> rowsChanged{true};  // the rows, not only their values
  // Row taps are ignored until the copied rows are drawn.
  std::atomic<bool> rowsDrawn{false};

  // Written by copyRows() and turnPage() under RenderLock.
  char heading[48] = "";
  Row shown[kMaxRows];
  uint8_t shownCount = 0;
  uint16_t page = 0;
  uint16_t pageCount = 1;
};

#endif  // CROSSPDA_PIM
