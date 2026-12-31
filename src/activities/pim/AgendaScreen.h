#pragma once

#if CROSSPDA_PIM

#include <PimAgenda.h>
#include <PimAgendaPages.h>
#include <PimHistory.h>
#include <PimWeather.h>
#include <PimWeatherView.h>

#include <atomic>

#include "PimScreen.h"

// The Agenda (spec pim-timeline; design D40; owner 2026-12-18): one timeline
// over the days of the reach, cut into pages around the current time
// (pim::ui::AgendaTimeline). Each day starts with its date line, and the
// entries are joined by a thin vertical line. The now page and later ones
// have a weather line at the top for a few hours ahead. The arrows move a
// page; Now, the Agenda slot and the Agenda button action return to the now
// page. Tapping an entry opens it, and Back shows the same page again from
// the place kept in the history.
class AgendaScreen final : public PimScreen {
 public:
  // `anchor`: the history's, pim::ui::agendaAnchor(); 0 for the now page.
  AgendaScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::ScrollAnchor& anchor);
  void loop() override;

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  bool highlightsAppSlot() const override { return true; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  void onStoreChanged() override {
    restart();
    show(page);
  }
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  int8_t actionArrow(uint8_t index) const override;
  void onAction(uint8_t index) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;

 private:
  // The icon at an entry's left.
  enum class Mark : uint8_t {
    None,
    Alarm,
    Event,
    TaskOpen,
    TaskDone,
    TaskOverdue,
    Note,
    Contact,
    Birthday,
    Anniversary,
    Target,
    Reading,
    Rain
  };
  struct Row {
    enum class Kind : uint8_t { Date, Weather, Now, Entry, Message };
    Kind kind = Kind::Entry;
    pim::PString time;  // an entry's time, in the column left of the line
    pim::PString label;
    pim::PString value;  // at the right
    Mark mark = Mark::None;
    pim::ui::WeatherSymbol symbol = pim::ui::WeatherSymbol::None;
    // What a tap opens: a PimNavigation::ScreenKind with `item` and `date`
    // (0: nothing), or the reading opening `index`.
    uint8_t screen = 0;
    pim::RecordId item{};
    uint32_t date = 0;
    bool reading = false;
    uint16_t index = 0;
  };
  static constexpr freeink::ui::ActionId kContentAction = kFirstScreenAction;
  static constexpr uint8_t kMaxRows = 16;

  // Loop task. restart() reads today again for the current time (the
  // timeline keeps the days it read until then); show() then draws a page
  // of it, the nearest one if `page` doesn't exist.
  void restart();
  void show(int page);
  void showNow() {
    restart();
    show(0);
  }
  void turnPage(int direction);
  void openRow(const Row& row);
  Row dateRow(uint32_t day) const;
  // The weather line: the forecast `weatherAheadHours` from now; false if
  // weather is off or not forecast for then.
  bool weatherRow(Row& row) const;
  Row entryRow(const pim::ui::AgendaEntry& entry, uint32_t day) const;
  // Once per visit: the reading log, and the default place's forecast with
  // its rain answer and rain warnings.
  void loadReading();
  void loadWeather();
  const pim::ui::RainWarning* warningFor(const pim::RecordId& item, uint32_t occurrence) const;
  // The local date and minute now; false (date 0) if the clock is not set.
  static bool localNow(uint32_t& date, uint16_t& minute);
  static void onContentEvent(const freeink::ui::ActionEvent& event, void* user);

  pim::ui::ScrollAnchor startAnchor;
  uint32_t today = 0;  // the local date and minute the timeline was read for
  uint16_t nowMinute = 0;
  pim::ui::AgendaFilter filter;
  uint8_t rowsPerPage = 3;
  unsigned long lastClockCheck = 0;
  // Loop task only. Its lines (PSRAM) are about 56 B each; a full reach of
  // 15 busy days is a few hundred lines, read a day at a time.
  pim::ui::AgendaTimeline timeline;
  bool readingLoaded = false;
  pim::PVector<pim::ui::ReadingOpen> reading;  // the reach's openings, PSRAM
  bool weatherLoaded = false;
  bool hasForecast = false;
  pim::ui::Forecast forecast;  // PSRAM: about 4.3 KB (7 days fetched: 168 hours of 24 B)
  pim::PVector<pim::ui::RainWarning> warnings;
  pim::PString rainLine;  // "Rain from 15:00 until 19:00"; empty if the forecast doesn't cover now

  // Written on the loop task under RenderLock; read by the render task.
  pim::PVector<Row> rows;
  int page = 0;
  bool canEarlier = false;
  bool canLater = false;
  // Written by the render task; read by the loop task under RenderLock.
  bool laidOut = false;
  freeink::ui::Rect area{};
  int16_t rowHeight = 1;
};

#endif  // CROSSPDA_PIM
