#pragma once

#if CROSSPDA_PIM

#include <PimDateFormat.h>
#include <PimEventTime.h>
#include <PimTaskEdit.h>
#include <PimWeatherView.h>

#include <atomic>

#include "PimRecordScreen.h"

// One event (spec pim-item-screens "Opening a record shows its content
// first"): title, day, time, repeat, location, due date if also a task,
// notes and linked items. Details as design D22 "As built (4.7)".
class EventViewScreen final : public PimRecordScreen {
 public:
  // `date`: the occurrence opened, for a repeating event (0 = its start).
  EventViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                  pim::ui::AppSlot app, uint32_t date);

 protected:
  const char* title() const override;
  void onNew() override;
  void onDetails() override;
  void confirmDelete() override;
  // A repeating event asks "Only <date>" or "All dates" first (spec
  // "Changing a repeating event asks what to change"); Repeat always
  // changes the series.
  void saveShown(std::function<bool(pim::Item&)> change) override;
  void reload() override { load(); }
  void onEnterScreen() override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void renderOverlay() override { drawn = true; }

 private:
  static constexpr freeink::ui::ActionId kTitleAction = kFirstScreenAction;

  // Loop task: reads the event, then swaps its texts in under RenderLock.
  void load();
  // Its own Details lines; the event settings are shared (design D33).
  static constexpr uint8_t kTitlePart = 0;
  static constexpr uint8_t kAddNotePart = 1;
  void editPart(uint8_t part) override;
  uint32_t eventDate() const override { return shownDate; }
  // Moves the shown occurrence to `date`, or (asked) the series by the same
  // calendar step (pim::ui::seriesShift).
  void moveEventTo(uint32_t date) override;
  // Saves `change` to a copy of the shown occurrence in its place, then
  // shows the copy.
  void saveOccurrence(const std::function<bool(pim::Item&)>& change);
  // "Only Tue 8 Dec" (false) or "All dates" (true); all at once when the
  // shown date isn't one of the series'.
  void askWhich(const char* title, std::function<void(bool all)> onChoice);
  // Loop task (reads the card): the forecast at the event's place and time,
  // if its location is a saved place and it falls within the next 7 days,
  // or runs into them (spec "Weather for an event's location"); "" otherwise.
  // `shown`: the occurrence in device time (pim::ui::eventInDeviceTime).
  void loadWeather(const pim::ui::ShownTimes& shown, const pim::PString& location, char (&text)[40],
                   pim::ui::WeatherSymbol& symbol) const;
  static void onEvent(const freeink::ui::ActionEvent& event, void* user);

  uint32_t occurrence;  // loop task
  // Read by the render task under RenderLock.
  pim::PString eventTitle;
  pim::PString eventBody;
  char dayText[pim::ui::kDateTextSize] = "";
  char timeText[2 * pim::ui::kDateTextSize + 16] = "";
  // An event whose zone reads differently: its own times, "09:00-10:00  New York / Toronto".
  char zoneText[64] = "";
  const char* repeatText = "";  // a translated string, or "" if it doesn't repeat
  pim::PString locationText;
  char dueText[pim::ui::kDateTextSize + 32] = "";  // also a task: "Due Mon 7 Dec"
  char weatherText[40] = "";                       // "12°C  60%  12 mph"
  pim::ui::WeatherSymbol weatherSymbol = pim::ui::WeatherSymbol::None;
  std::atomic<bool> drawn{false};
  // Loop task.
  uint32_t shownDate = 0;          // the occurrence shown: its start date in the event's own zone
  uint32_t shownDeviceDate = 0;    // the same start's date on this device
  bool series = false;             // repeats: changes ask which dates
  bool shownIsOccurrence = false;  // the series gives shownDate, so "Only" can work
};

#endif  // CROSSPDA_PIM
