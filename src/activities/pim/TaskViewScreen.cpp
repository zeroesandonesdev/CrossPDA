#if CROSSPDA_PIM

#include "TaskViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimCategories.h>
#include <PimEventEdit.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>
#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "CrossPointSettings.h"
#include "PimNavigation.h"
#include "PimService.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {

constexpr int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif
constexpr int16_t kBox = 28;
constexpr int16_t kPriorityCell = 40;  // one of "1 2 3 4 5"

void formatDay(char* out, const size_t size, const uint32_t date) {
  pim::ui::formatDate(out, size, date, pim::ui::DateStyle::Short, PIM_SERVICE.settings().appearance.dateOrder,
                      pim::ui::kEnglishDateNames);
}

uint32_t today() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  return PIM_SERVICE.localNow(date, seconds) ? date : 0;
}

}  // namespace

TaskViewScreen::TaskViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                               const pim::ui::AppSlot app)
    : PimRecordScreen("PimTaskView", renderer, mappedInput, app, item) {}

const char* TaskViewScreen::title() const { return tr(STR_PIM_TASKS); }

void TaskViewScreen::onEnterScreen() {
  app.on(kTickAction, &TaskViewScreen::onEvent, this);
  app.on(kOpenAction, &TaskViewScreen::onEvent, this);
  app.on(kFieldAction, &TaskViewScreen::onEvent, this);
  registerLinked();
  registerPages();
  load();
}

void TaskViewScreen::load() {
  pim::Item task;
  const bool ok = PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, task) && !task.trashedAt &&
                  (task.roles & pim::kRoleTask);
  pim::ui::TaskRow row;
  pim::PVector<TaskRowView> rows;
  char due[sizeof(dueText)] = "";
  char repeats[sizeof(repeatShown)] = "";
  char missed[sizeof(missedText)] = "";
  char heading[sizeof(subtaskHeading)] = "";
  char when[sizeof(eventText)] = "";
  pim::PString category;
  if (ok) {
    pim::PimStore& store = PIM_SERVICE.store();
    const uint32_t now = today();
    row.id = item;
    row.priority = task.priority;
    row.done = task.done;
    // A rule this firmware can't read is treated as none, so the task can still be ticked.
    pim::RepeatRule rule;
    row.repeating = !task.repeatRule.empty() && pim::parseRule(task.repeatRule.data(), task.repeatRule.size(), rule);
    const uint32_t dueDate = task.dueDate ? *task.dueDate : 0;
    repeatText(row.repeating ? task.repeatRule : pim::PString(), dueDate, repeats, sizeof(repeats));
    if (row.repeating) {
      // Next: the date a tick handles (spec "Task view layout").
      row.dateUnknown = now == 0;
      snprintf(due, sizeof(due), "-");
      if (now != 0) {
        const pim::PimStore::TaskDue d = store.taskDue(item, now);
        if (d.missed != 0) formatDay(missed, sizeof(missed), d.missed);
        if (d.next != 0) formatDay(due, sizeof(due), d.next);
        row.done = d.missed == 0 && d.next == 0;  // the rule has ended
      }
    } else if (dueDate != 0) {
      formatDay(due, sizeof(due), dueDate);
    } else {
      snprintf(due, sizeof(due), "%s", tr(STR_PIM_NO_DUE_DATE));
    }
    const pim::Tag* tag = store.tag(pim::ui::categoryOf(store, item));
    category = tag ? tag->name : pim::PString(tr(STR_NONE_OPT));
    // Spec "Same item from two apps": an event too shows its day and time.
    if (task.roles & pim::kRoleEvent) {
      const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
      char day[pim::ui::kDateTextSize];
      char time[sizeof(when)];
      pim::ui::formatDate(day, sizeof(day), task.startDate, pim::ui::DateStyle::Short, order,
                          pim::ui::kEnglishDateNames);
      pim::ui::formatEventTime(time, sizeof(time), task, 0, order, SETTINGS.clockFormat != 1,
                               pim::ui::kEnglishDateNames, tr(STR_PIM_ALL_DAY));
      if (pim::ui::occurrenceEnd(task, 0) == task.startDate) {
        snprintf(when, sizeof(when), "%s %s", day, time);
      } else {
        snprintf(when, sizeof(when), "%s", time);
      }
    }
    const pim::PVector<pim::ui::TaskRow> children = pim::ui::subtaskRows(store, item, now);
    rows.reserve(children.size());
    const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
    for (const pim::ui::TaskRow& child : children) {
      TaskRowView view;
      if (fillTaskRow(store, child, order, view)) rows.push_back(std::move(view));
    }
    const pim::PimStore::Progress progress = store.progress(item);
    if (progress.subtasks > 0) {
      snprintf(heading, sizeof(heading), tr(STR_PIM_SUBTASKS_FORMAT), static_cast<unsigned>(progress.done),
               static_cast<unsigned>(progress.subtasks));
    }
  }
  notebook = task.notebook;
  const bool top = ok && pim::isZeroId(PIM_SERVICE.store().parentOf(item));
  loadLinked();
  {
    RenderLock lock;
    found = ok;
    topLevel = top;
    taskTitle.swap(task.title);
    taskBody.swap(task.body);
    self = row;
    priority = task.priority;
    categoryText.swap(category);
    std::copy(due, due + sizeof(due), dueText);
    std::copy(repeats, repeats + sizeof(repeats), repeatShown);
    std::copy(when, when + sizeof(when), eventText);
    std::copy(missed, missed + sizeof(missed), missedText);
    std::copy(heading, heading + sizeof(heading), subtaskHeading);
    subtasks.swap(rows);
    rowsDrawn = false;
  }
  requestUpdate();
}

// Spec pim-item-screens "Record action bar": a new task in this task's notebook,
// then opened; opened from Tasks, it is made a subtask of this task.
void TaskViewScreen::onNew() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::RecordId into = pim::ui::newItemNotebook(notebook, PIM_SERVICE.store());
  const pim::RecordId parent = appSlot() == pim::ui::AppSlot::Tasks ? item : pim::RecordId{};
  newTask(into, parent);
}

// Spec pim-item-screens "Details menu for settings and links"; each choice
// saves at once (design D28, D33, D40).
void TaskViewScreen::onDetails() {
  DetailsEntry own[kMaxDetails];
  size_t count = 0;
  own[count++] = {tr(STR_PIM_TITLE), kTitlePart};
  count += addRoleSettings(pim::kRoleTask, own + count);
  showDetails(pim::kRoleTask, own, count);
}

void TaskViewScreen::editPart(const uint8_t part) {
  if (part == kTitlePart) editTitle(taskTitle);
}

// A tapped line opens its choices at once (design D40).
void TaskViewScreen::editField(const int16_t field) {
  switch (field) {
    case kTitleField:
      editTitle(taskTitle);
      return;
    case kDueField:
      editTaskPart(TaskPart::DueDate);
      return;
    case kRepeatField:
      editTaskPart(TaskPart::Repeat);
      return;
    case kCategoryField:
      if (topLevel) editTaskPart(TaskPart::Category);  // a subtask follows its parent's
      return;
    case kPriorityField:
      editTaskPart(TaskPart::Priority);
      return;
    default:
      return;
  }
}

void TaskViewScreen::onEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<TaskViewScreen*>(user);
  if (!self->rowsDrawn || !self->found) return;
  if (event.action == kFieldAction) {
    self->editField(event.value);
    return;
  }
  if (event.action == kTickAction && event.value < 0) {
    self->tickTask(self->self, [self] { self->load(); });
    return;
  }
  // The loop task is the only writer of `subtasks`, so it reads without the lock.
  if (event.value < 0 || static_cast<size_t>(event.value) >= self->subtasks.size()) return;
  const TaskRowView& row = self->subtasks[event.value];
  if (event.action == kTickAction) {
    self->tickTask(row.task, [self] { self->load(); });
  } else {
    self->app.clearTapFlash();
    PimNavigation::openItem(self->renderer, self->mappedInput, PimNavigation::kScreenTaskView, self->appSlot(),
                            row.task.id);
  }
}

void TaskViewScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  auto& target = screen.target();
  if (!found) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    target.text(content, tr(STR_PIM_TASK_GONE), style);
    return;
  }
  const fui::TextStyle body = screen.theme().bodyText;
  const fui::TextStyle small = screen.theme().smallText;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t smallHeight = target.lineHeight(small.font);
  const auto headingHeight = static_cast<int16_t>(renderer.getLineHeight(kTitleFont));
  const auto left = static_cast<int16_t>(content.x + kViewSide);
  const auto width = static_cast<int16_t>(content.width - 2 * kViewSide);
  const auto lineStep = static_cast<int16_t>(std::max<int16_t>(bodyHeight, kMinLineHeight) + kViewGap);

  // The blocks, in the spec's order: the lines, the notes, the subtasks, the linked items.
  blocks.clear();
  kinds.clear();
  const auto add = [&](const Kind kind, const int16_t height, const uint8_t taps, const uint32_t index = 0) {
    blocks.push_back(pim::ui::ViewBlock{height, taps});
    kinds.push_back(Block{kind, index});
  };
  add(Kind::Due, lineStep, 1);
  if (missedText[0]) add(Kind::Missed, lineStep, 0);
  add(Kind::Repeat, lineStep, 1);
  add(Kind::Category, lineStep, topLevel ? 1 : 0);
  add(Kind::Priority, lineStep, 1);
  if (eventText[0]) add(Kind::Event, lineStep, 0);
  wrapNotes(screen, taskBody, width);
  for (uint32_t i = 0; i < noteLines.size(); ++i) add(Kind::Note, smallHeight, 0, i);
  if (!noteLines.empty()) blocks.back().height = static_cast<int16_t>(blocks.back().height + kViewGap);
  if (!subtasks.empty()) {
    add(Kind::SubHeading, static_cast<int16_t>(smallHeight + 4), 0);
    for (uint32_t i = 0; i < subtasks.size(); ++i) add(Kind::Subtask, kSubtaskRowHeight, 2, i);
  }
  const int16_t linkedRows = linkedHeight();
  if (linkedRows > 0) {
    add(Kind::Linked, static_cast<int16_t>(linkedRows + kViewGap), linkedTaps());
  }

  const auto headHeight = static_cast<int16_t>(headingHeight + kViewGap);
  starts.resize(blocks.size() + 1);
  uint16_t pages = 1;
  const uint16_t shown = layoutPages(blocks.data(), blocks.size(), content, headHeight, 2, starts.data(), pages);
  const size_t from = starts[shown];
  const size_t to = shown + 1 < pages ? starts[shown + 1] : blocks.size();

  auto y = static_cast<int16_t>(content.y + kViewTop);
  if (shown == 0) {
    // The tick box and title (spec: a repeating task is done with its tick box).
    const fui::Rect box{left, static_cast<int16_t>(y + (headingHeight - kBox) / 2), kBox, kBox};
    target.stroke(box, fui::Paint::solid(fui::Color::Black), 2);
    if (self.done) {
      const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
      const fui::Point a{static_cast<int16_t>(box.x + 6), static_cast<int16_t>(box.y + kBox / 2)};
      const fui::Point b{static_cast<int16_t>(box.x + kBox / 2 - 1), static_cast<int16_t>(box.y + kBox - 7)};
      const fui::Point c{static_cast<int16_t>(box.x + kBox - 6), static_cast<int16_t>(box.y + 6)};
      target.line(a, b, 3, ink);
      target.line(b, c, 3, ink);
    }
    if (pim::ui::taskTickable(self)) {
      screen.frame().hit(fui::Rect{content.x, y, static_cast<int16_t>(kViewSide + kBox + kViewGap * 2), headingHeight},
                         kTickAction, -1, fui::InputTouch);
    } else {
      greyOut(box);
    }
    const auto titleX = static_cast<int16_t>(left + kBox + kViewGap * 2);
    const char* shownTitle = taskTitle.empty() ? tr(STR_PIM_UNTITLED) : taskTitle.c_str();
    screen.frame().hit(fui::Rect{titleX, y, static_cast<int16_t>(content.x + content.width - titleX), headingHeight},
                       kFieldAction, kTitleField, fui::InputTouch);
    renderer.drawText(kTitleFont, titleX, y,
                      renderer.truncatedText(kTitleFont, shownTitle, static_cast<int16_t>(left + width - titleX),
                                             EpdFontFamily::BOLD)
                          .c_str(),
                      true, EpdFontFamily::BOLD);
    y = static_cast<int16_t>(y + headHeight);
  }

  for (size_t i = from; i < to; ++i) {
    const fui::Rect row{content.x, y, content.width, blocks[i].height};
    const fui::Rect line{content.x, static_cast<int16_t>(y + (lineStep - kViewGap - bodyHeight) / 2), content.width,
                         bodyHeight};
    const auto field = [&](const int16_t value) {
      screen.frame().hit(fui::Rect{content.x, y, content.width, lineStep}, kFieldAction, value, fui::InputTouch);
    };
    switch (kinds[i].kind) {
      case Kind::Due:
        drawLabelled(screen, line, self.repeating ? tr(STR_PIM_NEXT_DUE) : tr(STR_PIM_DUE), dueText);
        field(kDueField);
        break;
      case Kind::Missed:
        drawLabelled(screen, line, tr(STR_PIM_MISSED), missedText);
        break;
      case Kind::Repeat:
        drawLabelled(screen, line, tr(STR_PIM_REPEAT), repeatShown);
        field(kRepeatField);
        break;
      case Kind::Category:
        drawLabelled(screen, line, tr(STR_PIM_CATEGORY), categoryText.c_str());
        if (topLevel) field(kCategoryField);
        break;
      case Kind::Priority: {
        // "1 2 3 4 5", the task's own marked (spec "Task view layout").
        drawLabelled(screen, line, tr(STR_PIM_PRIORITY), "");
        const auto cellY = static_cast<int16_t>(y + (lineStep - kViewGap - kPriorityCell) / 2);
        for (int p = 1; p <= 5; ++p) {
          const fui::Rect cell{static_cast<int16_t>(left + kLabelWidth + (p - 1) * (kPriorityCell + kViewGap)), cellY,
                               kPriorityCell, kPriorityCell};
          char digit[2] = {static_cast<char>('0' + p), '\0'};
          fui::TextStyle style = body;
          style.align = fui::TextAlign::Center;
          if (p == priority) {
            target.fill(cell, fui::Paint::solid(fui::Color::Black), 6);
            style.inverted = true;
          }
          target.text(fui::Rect{cell.x, static_cast<int16_t>(cell.y + (kPriorityCell - bodyHeight) / 2), cell.width,
                                bodyHeight},
                      digit, style);
        }
        field(kPriorityField);
        break;
      }
      case Kind::Event:
        drawLabelled(screen, line, roleLabel(pim::kRoleEvent), eventText);
        break;
      case Kind::Note:
        drawNoteLine(screen, fui::Rect{content.x, y, content.width, smallHeight}, taskBody, kinds[i].index);
        break;
      case Kind::SubHeading: {
        fui::TextStyle label = small;
        label.bold = true;
        target.text(fui::Rect{left, y, width, smallHeight}, subtaskHeading, label);
        break;
      }
      case Kind::Subtask: {
        const auto value = static_cast<int16_t>(kinds[i].index);
        screen.frame().hit(row, kOpenAction, value, fui::InputTouch);
        // Subtasks start at depth 1; the first level is drawn without an indent.
        const TaskRowView& view = subtasks[kinds[i].index];
        const fui::Rect box = drawTaskRow(*this, screen, view, row, static_cast<uint8_t>(view.task.depth - 1));
        if (box.width > 0) screen.frame().hit(box, kTickAction, value, fui::InputTouch);
        break;
      }
      case Kind::Linked:
        drawLinked(screen, fui::Rect{content.x, y, content.width, linkedRows});
        break;
    }
    y = static_cast<int16_t>(y + blocks[i].height);
  }
  drawPageArrows(screen, content, shown, pages);
}

#endif  // CROSSPDA_PIM
