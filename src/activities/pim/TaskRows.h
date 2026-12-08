#pragma once

#if CROSSPDA_PIM

#include <PimDateFormat.h>
#include <PimList.h>

#include "PimScreen.h"

// A task row as the Tasks list and the task view draw it: tick box,
// priority, title, link mark, done/total subtasks and due date.
struct TaskRowView {
  pim::ui::TaskRow task;
  pim::PString title;
  char due[pim::ui::kDateTextSize + 32] = "";  // "4 Dec" or "Missed 2 Dec"
  char progress[16] = "";                       // "1/3"
  bool linked = false;
};

// Loop task: the texts for `task`; false if it is gone.
bool fillTaskRow(const pim::PimStore& store, const pim::ui::TaskRow& task, pim::ui::DateOrder order,
                 TaskRowView& out);

// Render task: draws `row` in `rect`, indented `indent` levels. Returns the
// tick box's tap area (the row's left part), or an empty rect if the box
// can't be ticked.
freeink::ui::Rect drawTaskRow(const PimScreen& owner, UiAppHost::UiScreen& screen, const TaskRowView& row,
                              freeink::ui::Rect rect, uint8_t indent);

#endif  // CROSSPDA_PIM
