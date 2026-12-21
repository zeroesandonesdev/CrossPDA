#pragma once

#if CROSSPDA_PIM

#include <PimWeather.h>

#include <atomic>

#include "PimScreen.h"
#include "PimWeatherFetch.h"

// Saved weather places (spec pim-weather "Saved places"), from Settings >
// Organiser > Weather. A search row on top: empty, the saved places, the
// default marked, each with its last forecast's temperature and age; with
// a typed name, Open-Meteo's matches, and a tap saves one. A saved place's
// tap offers Default, Up, Down, Rename and Delete. Update fetches every
// place's forecast now, and a newly saved place is fetched at once.
// Searches and fetches run as a weather job on a worker (PimWeatherFetch.h),
// so the screen keeps taking input; leaving the screen cancels the job.
// Failures show in the screen, not in popups.
class WeatherPlacesScreen final : public PimScreen {
 public:
  WeatherPlacesScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void loop() override;
  void onExit() override;
  // A failed job's message: no network reads "Place search needs Wi-Fi" or
  // "Weather needs Wi-Fi".
  static const char* failureText(pim_weather::JobState state, bool search);
  // How long leaving a screen waits for a cancelled job.
  static constexpr unsigned long kStopWaitMs = 2000;

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  bool onBack() override;
  bool backEnabled() const override { return true; }
  uint8_t actionCount() const override { return 1; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;

 private:
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;
  static constexpr freeink::ui::ActionId kSearchAction = kFirstScreenAction + 1;
  static constexpr uint8_t kMaxRows = 10;  // kMaxWeatherPlaces and kMaxPlaceResults
  enum class Waiting : uint8_t { None, Search, Fetch };

  void typeQuery();
  void startSearch();
  // Handles a started job's state: Running waits for it, others are shown.
  void started(pim_weather::JobState state, Waiting kind);
  void finishJob(pim_weather::JobState state);
  void showPlaces();
  // Loop task (reads the card): fills placeInfo.
  void loadPlaceInfo();
  static const char* fetchText(pim_weather::JobState state);
  void choosePlaceAction(size_t index);
  void renamePlace(size_t index);
  void savePlace(size_t index);
  // Saves `changed` as the weather settings and redraws the places.
  void saveWeather(const pim::ui::WeatherSettings& changed);
  void redraw();
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onSearchEvent(const freeink::ui::ActionEvent& event, void* user);

  // Written on the loop task under RenderLock; read by the render task.
  pim::PString query;  // empty: the saved places are shown
  Waiting waiting = Waiting::None;
  bool searchQueued = false;   // typed while another job ran
  const char* note = nullptr;  // instead of search results: Loading, a failure, Nothing found
  pim::PVector<pim::ui::PlaceResult> results;
  pim::PVector<pim::PString> resultLabels;  // "Name, region"
  // Per saved place: "Default · 12°C · 5 h old".
  pim::PVector<pim::PString> placeInfo;
  // Update's progress or end.
  pim_weather::JobState lastFetch = pim_weather::JobState::Idle;
  std::atomic<bool> rowsDrawn{false};
};

#endif  // CROSSPDA_PIM
