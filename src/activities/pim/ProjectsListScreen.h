#pragma once

#if CROSSPDA_PIM

#include <PimProjects.h>

#include "PimListScreen.h"

// The Projects list (pim-projects design D11, spec pim-item-screens
// "Projects list"): the name, then the status and target date ("No target")
// on each row, all from the summaries; Show... picks Open (the default), All
// or Done; sorted by target date, none last, then by name. Projects have no
// notebook, so the title row has no picker. Search finds projects only.
class ProjectsListScreen final : public PimListScreen {
 public:
  ProjectsListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void searchHere() override { startSearch(pim::kRoleProject, false, true); }
  void onEnterScreen() override;
  void onNotebookChanged() override { loadProjects(false); }  // a sync changed the store
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;

  uint32_t listCount() const override { return static_cast<uint32_t>(rows.size()); }
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override { return rows[index].id; }
  const char* emptyText() const override;

 private:
  struct ProjectRowView {
    pim::RecordId id{};
    pim::PString name;
    char detail[48] = "";  // "In progress, 6 Dec 2025"
  };

  // Loop task: reads the summaries, then swaps the rows in under RenderLock.
  void loadProjects(bool restorePage);
  void pickShow();

  // Read by the render task under RenderLock.
  pim::PVector<ProjectRowView> rows;
  pim::ui::ProjectShow shown = pim::ui::ProjectShow::Open;
  bool anyProject = false;  // with no rows: whether Show... hides some
};

#endif  // CROSSPDA_PIM
