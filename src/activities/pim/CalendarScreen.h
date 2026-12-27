#pragma once

#if CROSSPDA_PIM

#include <PimCalendar.h>
#include <PimDateFormat.h>
#include <PimWeatherView.h>

#include <atomic>

#include "PimScreen.h"

// The Calendar (spec pim-item-screens "Calendar views and the view row",
// "Calendar action bar"): a view from the registry in the content area,
// with a 48 px view row under it holding Today and the view buttons.
// Previous and Next (the action bar, or Left and Right) move by the view's
// step, and the title's date opens the date picker. Its options are in
// Settings > Organiser > Calendar; the Earlier and Later bars, or holding
// Left and Right, turn the pages of a Day view or Week grid that doesn't fit
// (owner, 2026-12-09). The content is one tap area: the tap's position picks
// the box (calendarHit()), as a month has more boxes than UiAppHost has tap
// areas.
class CalendarScreen final : public PimScreen {
 public:
  // `date`: the day to show (YYYYMMDD), or 0 for today.
  CalendarScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t date);

 protected:
  const char* title() const override { return titleText; }
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;
  void onStoreChanged() override { show(view, date); }
  const char* pickerLabel() const override;
  void onNotebookPicker() override;
  bool titleTappable() const override { return true; }
  void onTitleTap() override;
  bool onButtonAction(pim::ui::ButtonAction action) override;
  bool onSideHold(bool right) override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;

 private:
  static constexpr freeink::ui::ActionId kViewRowAction = kFirstScreenAction;
  static constexpr freeink::ui::ActionId kContentAction = kFirstScreenAction + 1;

  // Loop task: reads the store for `view` around `date`, then swaps it in
  // under RenderLock, back on the first page.
  void show(pim::ui::CalendarViewId view, uint32_t date);
  void turnPage(int direction);
  void onBox(const pim::ui::CalendarBox& box);
  void newMenu();
  void newTodo(const pim::RecordId& notebook, bool floating);
  static void onViewRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onContentEvent(const freeink::ui::ActionEvent& event, void* user);

  // The next 7 days' weather for the default place (spec "Forecast on
  // calendar days"), worked out once a day from the cached forecast.
  struct DayWeather {
    uint32_t date = 0;
    pim::ui::WeatherSymbol symbol = pim::ui::WeatherSymbol::None;
    char highLow[16] = "";  // "14°/6°"
    char high[8] = "";      // "14°", when the low doesn't fit
  };
  static constexpr uint8_t kWeatherDays = 7;
  // Loop task: reads the card.
  void loadWeather(uint32_t today);
  const DayWeather* weatherFor(uint32_t date) const;
  // Render task, under RenderLock.
  void drawBox(UiScreen& screen, const pim::ui::CalendarBox& box) const;
  // The day's symbol and high/low in `rect`, measured: without the low,
  // then without text, when they don't fit. False if the day has none.
  bool drawWeather(UiScreen& screen, freeink::ui::Rect rect, uint32_t date, bool inverted) const;
  const pim::ui::CalendarEntry* entryOf(const pim::ui::CalendarBox& box, const pim::PString** title) const;

  // Written on the loop task under RenderLock; read by the render task.
  pim::ui::CalendarViewId view = pim::ui::CalendarViewId::Day;
  pim::ui::CalendarMode mode = pim::ui::CalendarMode::Events;  // what `source` holds
  bool wantTasks = false;                                      // the switch; loop task only
  uint32_t date = 0;
  uint32_t today = 0;
  pim::ui::CalendarDataSource source;
  pim::PVector<pim::PString> titles;  // one per entry, in the source's order
  int32_t scroll = 0;
  pim::PVector<int32_t> earlierPages;  // the scrolls of the pages before
  char titleText[pim::ui::kDateTextSize] = "";
  DayWeather weather[kWeatherDays];
  uint32_t weatherDate = 0;  // loop task: the day `weather` was worked out for
  // Built by the render task under RenderLock; the loop task reads it there.
  pim::ui::CalendarLayout layout;
  int16_t layoutLeft = 0;  // the view area's left edge, where hour labels go
  // False from show() or a page turn until the new layout is made: ignore
  // content taps and page turns.
  std::atomic<bool> laidOut{false};
};

#endif  // CROSSPDA_PIM
