#pragma once

#if CROSSPDA_PIM

#include <PimDateFormat.h>

#include "PimListScreen.h"

// The Tasks list (spec pim-item-screens "Tasks list shows priority, due date
// and progress"): a tick box, priority, title, link mark, subtask progress
// and due date on each row; subtasks two levels deep under their parent; a
// repeating task's latest missed and next dates. The rows are drawn here, as
// an SDK list row has one value and one tap area (design D1).
class TasksListScreen final : public PimListScreen {
 public:
  TasksListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;
  void onNotebookChanged() override;

  uint32_t listCount() const override { return static_cast<uint32_t>(rows.size()); }
  void fillRow(uint32_t, freeink::ui::ListItem&) const override {}  // drawn in buildContent()
  void onRow(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override { return rows[index].task.id; }
  const char* emptyText() const override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;

 private:
  static constexpr freeink::ui::ActionId kBoxAction = kFirstListAction;

  struct Row {
    pim::ui::TaskRow task;
    pim::PString title;
    char due[pim::ui::kDateTextSize + 32] = "";  // "4 Dec" or "Missed 2 Dec"
    char progress[16] = "";                       // "1/3"
    bool linked = false;
  };

  // Loop task: reads the store, then swaps the rows in under RenderLock.
  void loadTasks(bool restorePage);
  // Ticks or unticks a row's task; a repeating task's occurrence is completed.
  void tick(uint32_t index);
  static bool tickable(const pim::ui::TaskRow& task);
  void drawRow(UiScreen& screen, const Row& row, freeink::ui::Rect rect) const;
  static void onBoxEvent(const freeink::ui::ActionEvent& event, void* user);

  // Read by the render task under RenderLock.
  pim::PVector<Row> rows;
  bool showingOpen = true;
};

#endif  // CROSSPDA_PIM
