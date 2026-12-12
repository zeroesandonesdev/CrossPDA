#pragma once

#if CROSSPDA_PIM

#include <PimToday.h>
#include <PimWeatherView.h>

#include <atomic>
#include <string>

#include "PimScreen.h"

// Today (specs pim-home, pim-timeline; design D9). It opens on the Now page,
// the user's widgets alone (owner, 2026-12-11). Later and Earlier page
// through the timeline after and before it, a page at a time; Today (the
// action, the Today and Jump to today button actions, the Home slot and the
// Home gesture) returns to the Now page. Tapping an entry opens it, and Back
// rebuilds the same page from the place kept in the history.
class TodayScreen final : public PimScreen {
 public:
  // `anchor`: the history's, pim::ui::toAnchor(TodayPlace); zero for the
  // Now page.
  TodayScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::ScrollAnchor& anchor);
  // Only the Now page: from a timeline page, Home comes back to it.
  bool isHomeActivity() const override;
  void loop() override;

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;

 private:
  // What a tap on a line does.
  enum class Tap : uint8_t { None, Item, Day, App, Book, Library, QuickNote, Notebook, Weather };
  struct Line {
    pim::PString label;
    pim::PString value;
    pim::ui::RowMark mark = pim::ui::RowMark::None;                // the icon at the left
    pim::ui::WeatherSymbol symbol = pim::ui::WeatherSymbol::None;  // or this one
    bool bold = false;
    Tap tap = Tap::None;
    uint8_t screen = 0;  // Item: PimNavigation::ScreenKind; App: pim::ui::AppSlot
    pim::RecordId item{};
    uint32_t date = 0;  // Item: an event's occurrence; Day: the day
  };
  static constexpr freeink::ui::ActionId kLineAction = kFirstScreenAction;
  // One tap area each; with the frame's, 22 of the 36.
  static constexpr uint8_t kMaxLines = 12;

  // Loop task: these read the store, then swap the lines in under RenderLock.
  void showNow();
  void showPlace(const pim::ui::TodayPlace& place);
  void turn(bool forward);
  void openLine(size_t index);
  // The Now page's lines, a widget at a time.
  void addWidgetLines(pim::PVector<Line>& out);
  Line singleLine(pim::ui::WidgetKind widget) const;
  static Line entryLine(pim::ui::WidgetKind widget, const pim::ui::WidgetEntry& entry, uint32_t today);
  Line timelineLine(const pim::ui::TimelineRow& row) const;
  // Loop task. The default place's forecast, read once per visit; the rain
  // answer and the rain warnings for outdoor events, with each Now page.
  void loadWeather();
  // The weather widget's entries: the rain answer (if the forecast covers
  // now) and the warnings.
  uint16_t weatherEntries() const;
  void addWeatherLines(const pim::ui::NowLine& at, uint16_t total, pim::PVector<Line>& out) const;
  // The warning for an event's occurrence (its start date), or null.
  const pim::ui::RainWarning* warningFor(const pim::RecordId& item, uint32_t occurrence) const;
  // Builds a page for `today` and `nowMinute`; empty if the store is closed.
  void buildPage(const pim::ui::TimelineRequest& request, pim::ui::TimelinePage& page) const;
  // Whether the timeline has anything that way from Now (a two-row page).
  bool hasEntries(bool forward) const;
  // Loop task, once per visit: the reading widget's book.
  void loadBook();
  // The local date and minute now; false (date 0) if the clock is not set.
  static bool localNow(uint32_t& date, uint16_t& minute);
  static void onLineEvent(const freeink::ui::ActionEvent& event, void* user);

  pim::ui::TodayPlace place;   // where the screen is; loop task
  pim::ui::TimelineKey first;  // the timeline page's first and last entries
  pim::ui::TimelineKey last;
  uint32_t today = 0;  // what the pages are built for (PimService keeps it)
  uint16_t nowMinute = 0;
  uint8_t linesPerPage = 1;
  unsigned long lastDayCheck = 0;
  // The reading widget's book, read once per visit.
  bool bookLoaded = false;
  bool hasBook = false;
  std::string bookPath;
  std::string bookTitle;
  int bookProgress = -1;
  bool weatherLoaded = false;
  bool hasForecast = false;
  pim::ui::Forecast forecast;  // PSRAM: about 4.3 KB (7 days fetched: 168 hours of 24 B)
  pim::PVector<pim::ui::RainWarning> warnings;
  pim::PString rainLine;  // "Rain from 15:00 until 19:00"; empty if the forecast doesn't cover now

  // Written on the loop task under RenderLock; read by the render task.
  pim::PVector<Line> lines;
  bool onNow = true;
  bool canEarlier = true;
  bool canLater = true;
  bool emptyPage = false;  // a timeline page with nothing on it
  // Line taps are ignored until the new lines are drawn, as tap areas still
  // carry the old lines' indexes.
  std::atomic<bool> linesDrawn{false};
};

#endif  // CROSSPDA_PIM
