#pragma once

#if CROSSPDA_PIM

#include <PimMemory.h>

#include "PimScreen.h"
#include "PimSyncJob.h"

// Sync (hub-sync task 7.2, spec pim-sync "The user starts a sync"): the paired
// computers with their last sync, Sync now, Wait for computer (each Sync now
// on the computer syncs; Back, Cancel or the sleep timer ends waiting), Pair
// with a computer (found
// computers or a typed address, then the code to check), and Advanced
// (Computer address: sync one pairing at a typed address; Reset sync
// identity; Restore). While the job runs
// the screen shows only its progress, the code or the hubs to choose from,
// and nothing else can be opened; then the result.
class SyncScreen final : public PimScreen {
 public:
  SyncScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);
  // The Sync button action: the next Sync screen starts Sync now on entry.
  static void syncOnOpen() { startOnOpen = true; }

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  void onExit() override;
  void loop() override;
  bool showsBack() const override { return mode == Mode::List || mode == Mode::Advanced; }
  bool backEnabled() const override { return mode == Mode::Advanced || PimScreen::backEnabled(); }
  uint8_t actionCount() const override;
  const char* actionLabel(uint8_t index) const override;
  void onAction(uint8_t index) override;
  bool onBack() override;
  bool onButtonAction(pim::ui::ButtonAction action) override;
  // Spec "No edits while a sync runs": nothing else opens.
  bool appStripLive() const override { return mode != Mode::Busy && PimScreen::appStripLive(); }
  int controlCentreTapBand() const override { return mode == Mode::Busy ? 0 : PimScreen::controlCentreTapBand(); }
  bool handleHomeGesture() override { return mode == Mode::Busy || PimScreen::handleHomeGesture(); }
  // Waiting allows the sleep timer: the job sends Abort 7 first.
  bool preventAutoSleep() override { return mode == Mode::Busy && !waitIdle; }

 private:
  enum class Mode : uint8_t { List, Advanced, Busy, Result };
  enum class Row : uint8_t {
    SyncNow,
    Wait,
    Pairing,
    Pair,
    AutoSync,  // shows the mode; opens Settings > Sync
    Advanced,
    WithAddress,
    ResetIdentity,
    Restore,
    Found,
    Address
  };
  struct RowInfo {
    Row row;
    uint8_t index;  // Pairing: in pairings; Found: in found
    pim::PString label;
    pim::PString value;
    bool enabled = true;
  };

  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;
  static constexpr size_t kMaxLines = 5;
  static constexpr uint8_t kMaxPairingRows = 8;
  static bool startOnOpen;
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);

  // Loop task; each swaps what it builds in under RenderLock.
  void showList(Mode listMode);
  void startJob(const pim_sync_job::Request& request);
  void pollJob();
  void showResult();
  void onRow(const RowInfo& row);
  void pairingMenu(uint8_t index);
  void chooseComputer();
  void typeAddress(pim_sync_job::Kind kind, pim::RecordId pairing, const pim::PString& remembered);
  void resetIdentity();
  void setLines(std::initializer_list<const char*> lines);
  bool failed() const;

  // Read by the render task under RenderLock.
  Mode mode = Mode::List;
  pim::PVector<RowInfo> rows;
  pim::PString lines[kMaxLines];
  size_t lineCount = 0;
  pim::PString bigText;  // the pairing code
  bool showsTryAgain = false;
  bool matchable = false;  // Stage::Code: Match is offered
  bool cancelling = false;

  // Loop task.
  pim_sync_job::Request lastRequest;
  pim_sync_job::Stage shownStage = pim_sync_job::Stage::Joining;
  uint32_t shownSent = UINT32_MAX;
  uint32_t shownReceived = UINT32_MAX;
  uint16_t shownSyncs = 0;
  bool waitIdle = false;   // Wait for computer, between sessions
  bool waitShown = false;  // Wait: a wait text is up; reconnecting keeps it
  unsigned long lastPoll = 0;
  pim::PVector<pim::RecordId> pairingIds;  // in row order
  // The open popup's title and labels: it keeps their pointers.
  pim::PString menuTitle;
  pim::PVector<pim::PString> menuNames;
  const char* menuLabels[kMaxPairingRows] = {};
};

#endif  // CROSSPDA_PIM
