#pragma once

#if CROSSPDA_PIM

#include <PimWeatherView.h>

#include <atomic>

#include "PimScreen.h"
#include "PimWeatherFetch.h"

// The Weather app (spec pim-weather), from the cached forecast only: Now
// with the quick answers, the hours (the next 48, or a day's), the 7 days
// and an hour's details. The view row at the bottom switches views; the
// title row's chip switches places or opens the saved places. Update
// fetches stale forecasts, as Update on the saved places screen does; a
// failed update is shown on Now with the forecast's age, not in a popup.
class WeatherScreen final : public PimScreen {
 public:
  WeatherScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void loop() override;
  void onExit() override;

 protected:
  const char* title() const override;
  const char* pickerLabel() const override;
  void onNotebookPicker() override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;
  bool onBack() override;
  bool backEnabled() const override { return true; }

 private:
  enum class View : uint8_t { Now, Hours, Week, Details };
  static constexpr freeink::ui::ActionId kViewRowAction = kFirstScreenAction;
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction + 1;
  static constexpr freeink::ui::ActionId kPlacesAction = kFirstScreenAction + 2;
  static constexpr uint8_t kMaxRows = 12;
  static constexpr uint8_t kNextHours = 48;  // the hours view from now
  static constexpr uint8_t kWeekDays = 7;

  // A row of the details: its icon and text.
  struct DetailLine {
    freeink::ui::BitmapRef icon;
    char text[48];
  };
  static constexpr size_t kMaxDetails = 13;  // the hour, then up to 12 details

  // Loop task: reads place `place`'s forecast from the card, then swaps it
  // in under RenderLock and shows `view`.
  void load(size_t place);
  // Loop task: shows `view` (day: the date whose hours to show, 0 for the
  // next 48; hour: the details' hour index, -1 for now).
  void show(View view, uint32_t day = 0, int hour = -1);
  void turn(int direction);
  void startUpdate();
  static const char* problemText(pim_weather::JobState state);
  void openPlaces();
  void tapRow(int value);
  // The hour `hour` and its details (with its day's sunrise and sunset);
  // returns how many lines were written.
  size_t detailLines(int hour, DetailLine (&out)[kMaxDetails]) const;
  // Render task.
  void drawNow(UiScreen& screen, freeink::ui::Rect area) const;
  void drawRows(UiScreen& screen, freeink::ui::Rect area);
  void drawTable(UiScreen& screen, freeink::ui::Rect area);
  void drawViewRow(UiScreen& screen, freeink::ui::Rect row) const;
  static void onViewRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onPlacesEvent(const freeink::ui::ActionEvent& event, void* user);

  // Written on the loop task under RenderLock; read by the render task.
  View view = View::Now;
  size_t place = 0;  // index into the saved places
  bool hasForecast = false;
  pim::ui::Forecast forecast;  // PSRAM: about 4.3 KB (7 days fetched: 168 hours of 24 B)
  int64_t nowMs = 0;           // when the views were built
  uint32_t today = 0;
  uint32_t day = 0;     // Hours: the day shown, 0 for the next 48 hours
  int detailHour = -1;  // Details: the hour shown
  bool detailFromHours = false;
  int rangeFirst = 0;  // Hours: the first hour index; Week: the first day index
  int rangeCount = 0;  // rows the view has in all
  int pageFirst = 0;   // the first row shown, from rangeFirst
  uint8_t perPage = 1;
  bool updating = false;
  // The last update's end: shows why it failed (problemText).
  pim_weather::JobState lastUpdate = pim_weather::JobState::Idle;
  // Row taps are ignored until the new rows are drawn.
  std::atomic<bool> rowsDrawn{false};
};

#endif  // CROSSPDA_PIM
