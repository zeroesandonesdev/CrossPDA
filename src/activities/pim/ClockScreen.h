#pragma once

#if CROSSPDA_PIM

#include <PimClock.h>

#include "PimScreen.h"

// The Clock app (spec pim-clock): the world clock, stopwatch, countdown
// timer and alarms, switched by the icon row at the bottom. The stopwatch
// and timer are stored as UTC times (settings area 11), so they keep going
// while the device sleeps. A running stopwatch or timer redraws its number
// each second, and the world clock its times each minute, as windowed
// pushes (PimScreen::liveArea), not whole-screen redraws. Notices for
// timers and alarms are shown by every organiser screen (PimScreen).
class ClockScreen final : public PimScreen {
 public:
  enum class View : uint8_t { World, Stopwatch, Timer, Alarms };

  ClockScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, uint8_t view = 0);

  void loop() override;

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  uint8_t actionCount() const override;
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;
  bool liveArea(freeink::ui::Rect& out) const override;

 private:
  static constexpr freeink::ui::ActionId kViewRowAction = kFirstScreenAction;
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction + 1;
  static constexpr freeink::ui::ActionId kControlAction = kFirstScreenAction + 2;
  static constexpr uint8_t kMaxRows = 12;

  enum class Control : uint8_t { Start, Stop, Lap, Reset, Pause, Resume, Cancel };

  // Loop task.
  void show(View to);
  int16_t worldHeaderHeight() const;
  uint8_t rowsPerPage(View of) const;
  void saveSettings(const pim::ui::ClockSettings& changed);
  void saveState(const pim::ui::ClockState& changed);
  void turn(int direction);
  int rowCount() const;  // World places or alarms
  void addPlace();
  void tapPlace(size_t index);
  void newTimer();
  void customTimer();
  void startTimer(uint32_t seconds);
  void newAlarm();
  void tapAlarm(size_t index);
  void pickRepeat(size_t index);
  void pickDays(size_t index, uint8_t days, int shown);
  void editLabel(size_t index);
  void control(Control which);

  // Render task.
  void drawViewRow(UiScreen& screen, freeink::ui::Rect row) const;
  void drawWorld(UiScreen& screen, freeink::ui::Rect area);
  void drawStopwatch(UiScreen& screen, freeink::ui::Rect area);
  void drawTimer(UiScreen& screen, freeink::ui::Rect area);
  void drawAlarms(UiScreen& screen, freeink::ui::Rect area);
  // Large centred digits (the clock digits font), then `suffix` (AM, PM)
  // in `suffixStyle`; returns the digits' band.
  freeink::ui::Rect drawBigText(freeink::ui::Rect area, const char* digits, const char* suffix,
                                const freeink::ui::TextStyle& suffixStyle, UiScreen& screen) const;
  // Icon buttons side by side, centred under `y`; returns the bottom.
  int16_t drawControls(UiScreen& screen, freeink::ui::Rect area, int16_t y, const Control* controls,
                       const bool* enabled, int count) const;
  static void onViewRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onControlEvent(const freeink::ui::ActionEvent& event, void* user);

  // Written on the loop task under RenderLock; read by the render task.
  View view = View::World;
  int pageFirst = 0;
  // Places or alarms per page (rowsPerPage), set with `view`.
  uint8_t perPage = 1;
  // Render task: what liveArea() pushes.
  freeink::ui::Rect liveRect{};
  // Loop task: the UTC second and minute of the last live tick.
  int64_t lastSecond = 0;
  int64_t lastMinute = 0;  // set on entry
};

#endif  // CROSSPDA_PIM
