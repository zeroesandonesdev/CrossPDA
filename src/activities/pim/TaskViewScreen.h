#pragma once

#if CROSSPDA_PIM

#include <PimDateFormat.h>
#include <PimTaskEdit.h>

#include <string>

#include "PimRecordScreen.h"
#include "TaskRows.h"

// One task (spec pim-item-screens "Opening a record shows its content
// first"): its tick box and title, due date, priority and repeat; for a
// repeating task its missed and next dates with Done and Skip; its notes;
// then its subtasks two levels deep ("Subtasks are shown two levels deep"),
// each tickable and opening its own view. Previous and Next page through
// the subtasks. Its category and linked items are shown above the subtasks.
// Tapping the title edits it; Details changes the title, due date, priority,
// repeat or category and adds notes (design D27, D28). New on a task opened
// from Tasks makes a subtask of it.
class TaskViewScreen final : public PimRecordScreen {
 public:
  TaskViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                 pim::ui::AppSlot app);

 protected:
  const char* title() const override;
  void onNew() override;
  void onDetails() override;
  void reload() override { load(); }
  void onEnterScreen() override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void renderOverlay() override { rowsDrawn = true; }
  bool onButtonAction(pim::ui::ButtonAction action) override;

 private:
  static constexpr freeink::ui::ActionId kTickAction = kFirstScreenAction;      // value: -1 = the task, else a row
  static constexpr freeink::ui::ActionId kOpenAction = kFirstScreenAction + 1;  // value: a row on the page
  static constexpr freeink::ui::ActionId kOccurrenceAction = kFirstScreenAction + 2;  // 1 = done, 0 = skip
  static constexpr freeink::ui::ActionId kTitleAction = kFirstScreenAction + 3;
  static constexpr uint8_t kMaxSubtaskRows = 8;  // per page, within UiAppHost's tap areas
  static constexpr int16_t kSubtaskRowHeight = 48;

  // Loop task: reads the task and its subtasks, then swaps them in under RenderLock.
  void load();
  enum class EditPart : uint8_t { Title, DueDate, Priority, Repeat, Category, AddNote };  // Details order
  static const char* partLabel(EditPart part);
  void edit(EditPart part);
  void editTitle();
  void editDueDate();
  void typeDueDate();
  void editCategory();
  void typeCategory();
  // Re-reads the task, lets `change` edit it, then saves and shows it.
  void saveChange(const std::function<bool(pim::Item&)>& change);
  void handleOccurrence(bool completed);
  static void onEvent(const freeink::ui::ActionEvent& event, void* user);

  // Read by the render task under RenderLock.
  pim::PString taskTitle;
  pim::PString taskBody;
  pim::ui::TaskRow self;  // the task itself, for its tick box
  char dueText[pim::ui::kDateTextSize + 32] = "";
  char priorityText[32] = "";
  char categoryText[64] = "";   // "Category: House", or "" without one
  const char* repeatText = "";  // a translated string, or "" if it doesn't repeat
  char missedText[pim::ui::kDateTextSize + 32] = "";
  char nextText[pim::ui::kDateTextSize + 32] = "";
  char subtaskHeading[48] = "";
  pim::PVector<TaskRowView> subtasks;
  uint32_t subtaskTop = 0;                // first subtask row shown; loop task writes under RenderLock
  std::atomic<uint8_t> subtasksShown{0};  // written by the render task: rows that fit, for paging
  std::atomic<uint32_t> drawnTop{0};      // written by the render task: the first row drawn
  std::atomic<bool> rowsDrawn{false};
  // Loop task.
  uint32_t dueDate = 0;
  bool topLevel = true;  // no parent task: only these have a category
  pim::ui::RepeatChoice repeat = pim::ui::RepeatChoice::None;
};

#endif  // CROSSPDA_PIM
