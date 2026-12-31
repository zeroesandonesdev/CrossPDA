#pragma once

#if CROSSPDA_PIM

#include <PimDateFormat.h>
#include <PimTaskEdit.h>

#include <string>

#include "PimRecordScreen.h"
#include "TaskRows.h"

// One task (spec pim-item-screens "Task view layout"): its tick box and
// title, then labelled lines: Due (Next when it repeats), Repeat, Category
// and Priority as 1 2 3 4 5; its notes; its subtasks two levels deep ("Subtasks
// are shown two levels deep"), each tickable and opening its own view; then
// its linked items. Tapping the title or a line edits it at once (design
// D40). A repeating task is done with its tick box; there is no Done or Skip
// on the view (Details has Skip missed date, owner 2026-12-15).
// The view pages with Previous and Next when it runs over (19.5). New on a
// task opened from Tasks makes a subtask of it.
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
  void renderOverlay() override {
    PimRecordScreen::renderOverlay();
    rowsDrawn = true;
  }

 private:
  static constexpr freeink::ui::ActionId kTickAction = kFirstScreenAction;      // value: -1 = the task, else a subtask
  static constexpr freeink::ui::ActionId kOpenAction = kFirstScreenAction + 1;  // value: a subtask
  static constexpr freeink::ui::ActionId kFieldAction = kFirstScreenAction + 2;  // value: a Field
  static constexpr int16_t kSubtaskRowHeight = 48;
  enum Field : int16_t { kTitleField, kDueField, kRepeatField, kCategoryField, kPriorityField, kTimeField };

  // Loop task: reads the task and its subtasks, then swaps them in under RenderLock.
  void load();
  // Its own Details lines; the task settings are shared (design D33).
  static constexpr uint8_t kTitlePart = 0;
  void editPart(uint8_t part) override;
  void editField(int16_t field);
  static void onEvent(const freeink::ui::ActionEvent& event, void* user);

  // What a block of the view shows (spec "Task view layout").
  enum class Kind : uint8_t { Due, Missed, Repeat, Category, Priority, Event, Note, SubHeading, Subtask, Linked };
  struct Block {
    Kind kind;
    uint32_t index;  // the note line or subtask
  };
  // Render task only: this drawing's blocks and pages.
  pim::PVector<pim::ui::ViewBlock> blocks;
  pim::PVector<Block> kinds;
  pim::PVector<uint16_t> starts;

  // Read by the render task under RenderLock.
  pim::PString taskTitle;
  pim::PString taskBody;
  pim::ui::TaskRow self;  // the task itself, for its tick box
  char dueText[pim::ui::kDateTextSize + 16] = "";
  char repeatShown[48] = "";
  pim::PString categoryText;                             // the name, or "None"
  char eventText[2 * pim::ui::kDateTextSize + 16] = "";  // also an event: its time, or ""
  char missedText[pim::ui::kDateTextSize] = "";          // a repeating task's missed date, or ""
  char subtaskHeading[48] = "";
  uint8_t priority = 1;
  pim::PVector<TaskRowView> subtasks;
  std::atomic<bool> rowsDrawn{false};
  // Loop task, and read by the render task under RenderLock.
  bool topLevel = true;  // no parent task: only these have a category of their own
};

#endif  // CROSSPDA_PIM
