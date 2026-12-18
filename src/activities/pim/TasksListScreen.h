#pragma once

#if CROSSPDA_PIM

#include "PimListScreen.h"
#include "TaskRows.h"

// The Tasks list (spec pim-item-screens "Tasks list shows priority, due date
// and progress"): a tick box, priority, title, link mark, subtask progress
// and due date on each row; subtasks two levels deep under their parent; a
// repeating task's latest missed and next dates. The rows are drawn here, as
// an SDK list row has one value and one tap area (design D1). The title bar
// has the category filter ("Categories in every app"), and every notebook is
// shown.
class TasksListScreen final : public PimListScreen {
 public:
  TasksListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  void onAction(uint8_t index) override;
  // New: the keyboard, then the task in the default notebook, in the shown
  // category.
  void newTopTask();
  void onEnterScreen() override;
  void onNotebookChanged() override;
  const char* pickerLabel() const override;
  void onNotebookPicker() override;

  uint32_t listCount() const override { return static_cast<uint32_t>(rows.size()); }
  void fillRow(uint32_t, freeink::ui::ListItem&) const override {}  // drawn in buildContent()
  void onRow(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override { return rows[index].task.id; }
  const char* emptyText() const override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;

 private:
  static constexpr freeink::ui::ActionId kBoxAction = kFirstListAction;

  // Loop task: reads the store, then swaps the rows in under RenderLock.
  void loadTasks(bool restorePage);
  void tick(uint32_t index);
  static void onBoxEvent(const freeink::ui::ActionEvent& event, void* user);
  // Show: the status and due-date choices (owner 2026-12-18), each its own
  // popup, and the sort swap.
  void pickTaskShow();
  void pickTaskRange();
  void showChanged();

  // Read by the render task under RenderLock.
  pim::PVector<TaskRowView> rows;
  pim::ui::TaskShow shownStatus = pim::ui::TaskShow::Open;
  pim::ui::TaskRange shownRange = pim::ui::TaskRange::Any;
};

#endif  // CROSSPDA_PIM
