#pragma once

#if CROSSPDA_PIM

#include <I18n.h>
#include <PimDateFormat.h>
#include <PimProjects.h>

#include <atomic>

#include "PimRecordScreen.h"
#include "TaskRows.h"

// One project (pim-projects D11, D18), one list laid out as the other record
// views: on the first page the name, the start and target dates and the
// description; then a section per group (D9) with the type's icon, each row
// with its mark (a task's tick box, the others' list icons) and a line under
// it. Left and Right turn the pages, and past the ends open the previous or
// next project. Link (in New's place) adds a new or existing item.
class ProjectViewScreen final : public PimRecordScreen {
 public:
  ProjectViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& project,
                    pim::ui::AppSlot app);

 protected:
  const char* title() const override { return tr(STR_PIM_PROJECTS); }
  void onNew() override { showLink(); }
  bool linkInNew() const override { return true; }
  void newLinked() override;
  void linkHere(const pim::RecordId& chosen) override;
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
  // Details lines and the view's field taps; the date lines are first, in this order.
  enum Part : uint8_t { kStartPart, kTargetPart, kTitlePart, kDescriptionPart };
  static constexpr size_t kLines = 2;  // the date lines
  // Value: below tasks.size() an index into `tasks`, else into `rows` after them.
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;
  static constexpr freeink::ui::ActionId kFieldAction = kFirstScreenAction + 1;  // value: a Part
  static constexpr freeink::ui::ActionId kTickAction = kFirstScreenAction + 2;   // value: an index into `tasks`
  static constexpr size_t kValueSize = 32;
  static constexpr size_t kDetailSize = pim::ui::kDateTextSize + 16;

  // An event, note or contact row, its text made when the project is read.
  struct Row {
    pim::RecordId id{};
    uint32_t date = 0;  // events: the occurrence the view opens on
    pim::PString title;
    char detail[kDetailSize] = "";  // an event's date and time or "Earlier"
    bool linked = false;            // a note with links, marked as in the Notes list
  };

  // Loop task: reads the project and its groups (D9), then swaps them in
  // under RenderLock.
  void load();
  // The project `delta` places away in the Projects list, in this view's place.
  void openNeighbour(int delta);
  void joinProject(const pim::RecordId& member);
  // Sets the start or target date (0: none); a target before the start is refused.
  void saveDate(bool target, uint32_t date);
  void editDescription();
  // `group`: a ProjectGroup, whose role opens the item.
  void showRowMenu(const pim::RecordId& id, size_t group, uint32_t date);
  void drawRow(UiScreen& screen, const Row& row, size_t group, freeink::ui::Rect rect);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onFieldEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onTickEvent(const freeink::ui::ActionEvent& event, void* user);

  // Loop task only: what Details starts from.
  uint32_t startDate = 0;
  uint32_t targetDate = 0;

  // Written by the loop task under RenderLock; read by the render task.
  pim::PString name;
  pim::PString description;
  char values[kLines][kValueSize] = {};
  pim::PVector<Row> rows;                                   // events, notes and contacts, one group after another
  size_t groupStart[pim::ui::kProjectGroupCount + 1] = {};  // each group's first row in `rows` (none for tasks)
  pim::PVector<TaskRowView> tasks;                          // the open member tasks, nested (D17)
  // Render task only: this drawing's pages.
  pim::PVector<pim::ui::OverviewPage> pages;
  // Taps are ignored until the rows and lines they were drawn from are shown.
  std::atomic<bool> drawn{false};
};

#endif  // CROSSPDA_PIM
