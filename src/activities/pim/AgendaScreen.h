#pragma once

#if CROSSPDA_PIM

#include <PimAgenda.h>
#include <PimHistory.h>
#include <PimWeather.h>
#include <PimWeatherView.h>

#include <atomic>

#include "PimScreen.h"

// The Agenda (spec pim-timeline; design D40): one day per page, the date,
// its weather, then the day's entries in time order joined by a thin
// vertical line. Earlier and Later move a day, within the reach; Today, the
// Agenda slot and the Agenda button action return to today. A day with more
// entries than fit is shown in parts, through Earlier and More lines.
// Tapping an entry opens it, and Back shows the same page again from the
// place kept in the history.
class AgendaScreen final : public PimScreen {
 public:
  // `anchor`: the history's, pim::ui::agendaAnchor(); 0 for today.
  AgendaScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::ScrollAnchor& anchor);
  void loop() override;

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  bool highlightsAppSlot() const override { return true; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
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
    Reading,
    Rain
  };
  struct Row {
    enum class Kind : uint8_t { Date, Weather, Warning, Entry, Earlier, More };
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
  static constexpr uint8_t kMaxWarningRows = 3;

  // Loop task: these read the store, then swap the rows in under RenderLock.
  // `part`: kNowPart opens today at the part holding the current time.
  static constexpr uint8_t kNowPart = 0xFF;
  void show(uint32_t day, uint8_t part);
  void showToday() { show(today, kNowPart); }
  void turnDay(int direction);
  void openRow(const Row& row);
  void addHeaderRows(uint32_t day, pim::PVector<Row>& out) const;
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
  uint32_t today = 0;  // the local date and minute the page was built for
  uint16_t nowMinute = 0;
  pim::ui::AgendaFilter filter;
  uint8_t rowsPerPage = 3;
  unsigned long lastDayCheck = 0;
  bool readingLoaded = false;
  pim::PVector<pim::ui::ReadingOpen> reading;  // the reach's openings, PSRAM
  bool weatherLoaded = false;
  bool hasForecast = false;
  pim::ui::Forecast forecast;  // PSRAM: about 4.3 KB (7 days fetched: 168 hours of 24 B)
  pim::PVector<pim::ui::RainWarning> warnings;
  pim::PString rainLine;  // "Rain from 15:00 until 19:00"; empty if the forecast doesn't cover now

  // Written on the loop task under RenderLock; read by the render task.
  pim::PVector<Row> rows;
  uint32_t date = 0;  // the day shown
  uint8_t part = 0;
  bool onToday = true;
  bool canEarlier = false;
  bool canLater = false;
  // Written by the render task; read by the loop task under RenderLock.
  bool laidOut = false;
  freeink::ui::Rect area{};
  int16_t rowHeight = 1;
};

#endif  // CROSSPDA_PIM
