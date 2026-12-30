#pragma once

#if CROSSPDA_PIM

#include <I18n.h>
#include <PimProjects.h>

#include <atomic>

#include "PimRecordScreen.h"

// One project (pim-projects D11), laid out as the other record views: the
// tabs, the name, the summary lines and the description, then the members
// in a section per group (D9), paged with Left and Right.
class ProjectViewScreen final : public PimRecordScreen {
 public:
  ProjectViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& project,
                    pim::ui::AppSlot app);

 protected:
  const char* title() const override { return tr(STR_PIM_PROJECTS); }
  void onNew() override;
  void onDetails() override;
  void reload() override { load(); }
  void onEnterScreen() override;
  void deleteEffectSentence(char* out, size_t size) const override;
  bool onButtonAction(pim::ui::ButtonAction action) override;
  void editPart(uint8_t part) override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void renderOverlay() override {
    PimRecordScreen::renderOverlay();
    drawn = true;
  }

 private:
  // Details lines and the view's field taps; the summary lines are in this order.
  enum Part : uint8_t { kStatusPart, kPriorityPart, kStartPart, kTargetPart, kTitlePart, kDescriptionPart };
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;
  static constexpr freeink::ui::ActionId kFieldAction = kFirstScreenAction + 1;  // value: a Part
  static constexpr size_t kLines = 4;                                            // the summary's
  static constexpr size_t kValueSize = 32;
  static constexpr size_t kDetailSize = pim::ui::kDateTextSize + 16;

  // One member row of the Overview, its text made when the project is read.
  struct Row {
    pim::RecordId id{};
    uint32_t date = 0;  // events: the occurrence the view opens on
    pim::PString title;
    char detail[kDetailSize] = "";  // a task's due or missed date, an event's date and time or "Earlier"
  };

  // Loop task: reads the project and its groups (D9), then swaps them in
  // under RenderLock.
  void load();
  // The project `delta` places away in the Projects list, in this view's place.
  void openNeighbour(int delta);
  void newMember(int choice);
  void joinProject(const pim::RecordId& member);
  void editStatus();
  void editPriority();
  // Sets the start or target date (0: none); a target before the start is refused.
  void saveDate(bool target, uint32_t date);
  void editDescription();
  void drawTabs(UiScreen& screen, freeink::ui::Rect row);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onFieldEvent(const freeink::ui::ActionEvent& event, void* user);

  // Loop task only: what Details starts from.
  pim::ProjectStatus status = pim::ProjectStatus::NotStarted;
  pim::ProjectPriority priority = pim::ProjectPriority::Medium;
  uint32_t startDate = 0;
  uint32_t targetDate = 0;

  // Written by the loop task under RenderLock; read by the render task.
  pim::PString name;
  pim::PString description;
  char values[kLines][kValueSize] = {};
  pim::PVector<Row> rows;                                   // the groups' rows one after another
  size_t groupStart[pim::ui::kProjectGroupCount + 1] = {};  // each group's first row in `rows`
  // Render task only: this drawing's pages.
  pim::PVector<pim::ui::OverviewPage> pages;
  // Taps are ignored until the rows and lines they were drawn from are shown.
  std::atomic<bool> drawn{false};
};

#endif  // CROSSPDA_PIM
