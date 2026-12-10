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

constexpr int16_t kSide = 16;
constexpr int16_t kTop = 12;
constexpr int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif
constexpr int16_t kGap = 8;
constexpr int16_t kBox = 28;
constexpr int16_t kButtonWidth = 92;
constexpr int16_t kButtonHeight = 40;

void formatDay(char* out, const size_t size, const StrId format, const uint32_t date) {
  char day[pim::ui::kDateTextSize];
  pim::ui::formatDate(day, sizeof(day), date, pim::ui::DateStyle::Short, PIM_SERVICE.settings().appearance.dateOrder,
                      pim::ui::kEnglishDateNames);
  snprintf(out, size, I18N.get(format), day);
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
  app.on(kOccurrenceAction, &TaskViewScreen::onEvent, this);
  app.on(kTitleAction, &TaskViewScreen::onEvent, this);
  registerLinked();
  // Back from a followed link or subtask returns to the subtask page it was on.
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  if (!history.empty() && history.top().item == item) {
    subtaskTop = static_cast<uint32_t>(std::clamp<int64_t>(history.top().anchor.time, 0, UINT32_MAX));
  }
  load();
}

void TaskViewScreen::load() {
  pim::Item task;
  const bool ok = PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, task) && !task.trashedAt &&
                  (task.roles & pim::kRoleTask);
  pim::ui::TaskRow row;
  pim::PVector<TaskRowView> rows;
  char due[sizeof(dueText)] = "";
  char priority[sizeof(priorityText)] = "";
  char missed[sizeof(missedText)] = "";
  char next[sizeof(nextText)] = "";
  char heading[sizeof(subtaskHeading)] = "";
  const char* repeats = "";
  char category[sizeof(categoryText)] = "";
  char when[sizeof(eventText)] = "";
  if (ok) {
    pim::PimStore& store = PIM_SERVICE.store();
    const uint32_t now = today();
    row.id = item;
    row.priority = task.priority;
    row.done = task.done;
    // A rule this firmware can't read is treated as none, so the task can still be ticked.
    pim::RepeatRule rule;
    row.repeating = !task.repeatRule.empty() && pim::parseRule(task.repeatRule.data(), task.repeatRule.size(), rule);
    dueDate = task.dueDate ? *task.dueDate : 0;
    repeat = pim::ui::repeatChoiceOf(task.repeatRule, dueDate);
    if (dueDate != 0) {
      formatDay(due, sizeof(due), StrId::STR_PIM_DUE_FORMAT, dueDate);
    } else {
      snprintf(due, sizeof(due), "%s", tr(STR_PIM_NO_DUE_DATE));
    }
    snprintf(priority, sizeof(priority), tr(STR_PIM_PRIORITY_FORMAT), static_cast<unsigned>(task.priority));
    const pim::Tag* tag = store.tag(pim::ui::categoryOf(store, item));
    if (tag) snprintf(category, sizeof(category), tr(STR_PIM_CATEGORY_FORMAT), tag->name.c_str());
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
    if (row.repeating) {
      repeats = repeatLabel(repeat);
      row.dateUnknown = now == 0;
      if (now != 0) {
        const pim::PimStore::TaskDue d = store.taskDue(item, now);
        if (d.missed != 0) formatDay(missed, sizeof(missed), StrId::STR_PIM_MISSED_FORMAT, d.missed);
        if (d.next != 0) formatDay(next, sizeof(next), StrId::STR_PIM_NEXT_FORMAT, d.next);
        row.done = d.missed == 0 && d.next == 0;  // the rule has ended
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
  topLevel = ok && pim::isZeroId(PIM_SERVICE.store().parentOf(item));
  loadLinked();
  {
    RenderLock lock;
    found = ok;
    taskTitle.swap(task.title);
    taskBody.swap(task.body);
    self = row;
    std::copy(due, due + sizeof(due), dueText);
    std::copy(priority, priority + sizeof(priority), priorityText);
    std::copy(category, category + sizeof(category), categoryText);
    std::copy(when, when + sizeof(when), eventText);
    std::copy(missed, missed + sizeof(missed), missedText);
    std::copy(next, next + sizeof(next), nextText);
    std::copy(heading, heading + sizeof(heading), subtaskHeading);
    repeatText = repeats;
    subtasks.swap(rows);
    if (subtaskTop >= subtasks.size()) subtaskTop = 0;
    rowsDrawn = false;
  }
  requestUpdate();
}

// Spec pim-item-screens "Record action bar": a new task in this task's notebook,
// then opened; opened from Tasks, it is made a subtask of this task.
void TaskViewScreen::onNew() {
  if (!PIM_SERVICE.isOpen()) return;
  // From Tasks, a subtask of this task (spec "Record action bar").
  const pim::RecordId into = pim::ui::newItemNotebook(notebook, PIM_SERVICE.store());
  const pim::RecordId parent = appSlot() == pim::ui::AppSlot::Tasks ? item : pim::RecordId{};
  offerTemplates(pim::kRoleTask, pim::isZeroId(parent) ? tr(STR_PIM_NEW_TASK) : tr(STR_PIM_NEW_SUBTASK), {into, parent},
                 [this, into, parent] { newTask(into, parent); });
}

// Spec pim-item-screens "Details menu for settings and links"; each choice
// saves at once (design D28, D33).
void TaskViewScreen::onDetails() {
  DetailsEntry own[kMaxDetails];
  size_t count = 0;
  own[count++] = {tr(STR_PIM_TITLE), kTitlePart};
  count += addRoleSettings(pim::kRoleTask, own + count);
  own[count++] = {tr(STR_PIM_ADD_NOTE), kAddNotePart};
  showDetails(pim::kRoleTask, own, count);
}

void TaskViewScreen::editPart(const uint8_t part) {
  if (part == kTitlePart) {
    editTitle(taskTitle);
  } else if (part == kAddNotePart) {
    addNote();
  }
}

void TaskViewScreen::handleOccurrence(const bool completed) {
  const uint32_t now = today();
  if (!PIM_SERVICE.isOpen() || now == 0) return;
  if (!PIM_SERVICE.store().handleTaskOccurrence(item, now, completed)) LOG_ERR("PIM", "Occurrence not handled");
  load();
}

void TaskViewScreen::onEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<TaskViewScreen*>(user);
  if (!self->rowsDrawn || !self->found) return;
  if (event.action == kOccurrenceAction) {
    self->handleOccurrence(event.value == 1);
    return;
  }
  if (event.action == kTitleAction) {
    self->editTitle(self->taskTitle);
    return;
  }
  if (event.action == kTickAction && event.value < 0) {
    self->tickTask(self->self, [self] { self->load(); });
    return;
  }
  const uint32_t index = self->drawnTop + static_cast<uint32_t>(std::max<int16_t>(event.value, 0));
  if (index >= self->subtasks.size()) return;
  if (event.action == kTickAction) {
    self->tickTask(self->subtasks[index].task, [self] { self->load(); });
  } else {
    self->app.clearTapFlash();
    PimNavigation::openItem(self->renderer, self->mappedInput, PimNavigation::kScreenTaskView, self->appSlot(),
                            self->subtasks[index].task.id);
  }
}

bool TaskViewScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action != pim::ui::ButtonAction::Previous && action != pim::ui::ButtonAction::Next) return false;
  const uint8_t shown = subtasksShown;
  if (shown == 0) return false;
  uint32_t top = drawnTop;
  if (action == pim::ui::ButtonAction::Next && top + shown < subtasks.size()) top += shown;
  if (action == pim::ui::ButtonAction::Previous) top = top >= shown ? top - shown : 0;
  if (top != subtaskTop) {
    {
      RenderLock lock;
      subtaskTop = top;
      rowsDrawn = false;
    }
    // The anchor's time holds the first subtask shown.
    pim::ui::ScrollAnchor anchor;
    anchor.time = top;
    if (!PIM_SERVICE.history().empty()) PIM_SERVICE.history().setAnchor(anchor);
    requestUpdate();
  }
  return true;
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
  const auto left = static_cast<int16_t>(content.x + kSide);
  const auto width = static_cast<int16_t>(content.width - 2 * kSide);
  auto y = static_cast<int16_t>(content.y + kTop);

  // The tick box and title; a repeating task is handled by its dates below.
  auto titleX = left;
  if (!self.repeating) {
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
    screen.frame().hit(fui::Rect{content.x, y, static_cast<int16_t>(kSide + kBox + kGap * 2), headingHeight},
                       kTickAction, -1, fui::InputTouch);
    titleX = static_cast<int16_t>(left + kBox + kGap * 2);
  }
  const char* shownTitle = taskTitle.empty() ? tr(STR_PIM_UNTITLED) : taskTitle.c_str();
  const auto titleWidth = static_cast<int16_t>(left + width - titleX);
  screen.frame().hit(fui::Rect{titleX, y, static_cast<int16_t>(content.x + content.width - titleX), headingHeight},
                     kTitleAction, 0, fui::InputTouch);
  renderer.drawText(kTitleFont, titleX, y,
                    renderer.truncatedText(kTitleFont, shownTitle, titleWidth, EpdFontFamily::BOLD).c_str(), true,
                    EpdFontFamily::BOLD);
  y = static_cast<int16_t>(y + headingHeight + kGap);

  // Due date (for a repeating task, its repeat) and priority.
  target.text(fui::Rect{left, y, width, bodyHeight}, self.repeating ? repeatText : dueText, body);
  fui::TextStyle right = body;
  right.align = fui::TextAlign::Right;
  target.text(fui::Rect{left, y, width, bodyHeight}, priorityText, right);
  y = static_cast<int16_t>(y + bodyHeight + kGap);
  const char* extra[] = {eventText, categoryText};
  for (const char* line : extra) {
    if (!line[0]) continue;
    target.text(fui::Rect{left, y, width, bodyHeight}, line, body);
    y = static_cast<int16_t>(y + bodyHeight + kGap);
  }
  if (self.repeating) {
    // Done and Skip act on the missed date if there is one, else the next.
    const char* lines[] = {missedText, nextText};
    bool buttonsShown = false;
    for (const char* line : lines) {
      if (!line[0]) continue;
      const auto rowHeight = static_cast<int16_t>(std::max<int16_t>(bodyHeight, kButtonHeight));
      target.text(fui::Rect{left, static_cast<int16_t>(y + (rowHeight - bodyHeight) / 2), width, bodyHeight}, line,
                  body);
      if (!buttonsShown) {
        buttonsShown = true;
        const char* labels[] = {tr(STR_PIM_SKIP), tr(STR_PIM_COMPLETE)};
        auto x = static_cast<int16_t>(left + width - kButtonWidth);
        for (int16_t value = 0; value < 2; ++value) {  // Skip is drawn first, at the right edge
          const fui::Rect button{x, static_cast<int16_t>(y + (rowHeight - kButtonHeight) / 2), kButtonWidth,
                                 kButtonHeight};
          target.stroke(button, fui::Paint::solid(fui::Color::Black), 2, 6);
          fui::TextStyle label = body;
          label.align = fui::TextAlign::Center;
          target.text(fui::Rect{button.x, static_cast<int16_t>(button.y + (kButtonHeight - bodyHeight) / 2),
                                kButtonWidth, bodyHeight},
                      labels[value], label);
          screen.frame().hit(button, kOccurrenceAction, value, fui::InputTouch);
          x = static_cast<int16_t>(x - kButtonWidth - kGap);
        }
      }
      y = static_cast<int16_t>(y + rowHeight + kGap);
    }
  }

  // The task's notes, up to three lines.
  if (!taskBody.empty()) {
    fui::TextStyle notes = small;
    notes.maxLines = 3;
    target.text(fui::Rect{left, y, width, static_cast<int16_t>(smallHeight * 3)}, taskBody.c_str(), notes);
    y = static_cast<int16_t>(y + smallHeight * 3 + kGap);
  }

  // Linked items, then subtasks a page at a time.
  const int16_t linkedRows = linkedHeight();
  if (linkedRows > 0) {
    drawLinked(screen, fui::Rect{content.x, y, content.width, linkedRows});
    y = static_cast<int16_t>(y + linkedRows + kGap);
  }
  if (subtasks.empty()) {
    subtasksShown = 0;
    return;
  }
  fui::TextStyle label = small;
  label.bold = true;
  target.text(fui::Rect{left, y, width, smallHeight}, subtaskHeading, label);
  y = static_cast<int16_t>(y + smallHeight + 4);
  const int fit = std::max(1, (content.y + content.height - y) / kSubtaskRowHeight);
  const auto perPage = static_cast<uint8_t>(std::min<int>(fit, kMaxSubtaskRows));
  subtasksShown = perPage;
  // On a page boundary, even if the page size changed since it was set.
  const uint32_t top = std::min<uint32_t>(subtaskTop, static_cast<uint32_t>(subtasks.size() - 1)) / perPage * perPage;
  drawnTop = top;
  const uint32_t end = std::min<uint32_t>(static_cast<uint32_t>(subtasks.size()), top + perPage);
  if (subtasks.size() > perPage) {
    char page[16];
    snprintf(page, sizeof(page), "%u/%u", static_cast<unsigned>(top / perPage + 1),
             static_cast<unsigned>((subtasks.size() + perPage - 1) / perPage));
    fui::TextStyle pageStyle = small;
    pageStyle.align = fui::TextAlign::Right;
    target.text(fui::Rect{left, static_cast<int16_t>(y - smallHeight - 4), width, smallHeight}, page, pageStyle);
  }
  for (uint32_t i = top; i < end; ++i) {
    const auto value = static_cast<int16_t>(i - top);
    const fui::Rect rect{content.x, static_cast<int16_t>(y + value * kSubtaskRowHeight), content.width,
                         kSubtaskRowHeight};
    screen.frame().hit(rect, kOpenAction, value, fui::InputTouch);
    // Subtasks start at depth 1; the first level is drawn without an indent.
    const fui::Rect box =
        drawTaskRow(*this, screen, subtasks[i], rect, static_cast<uint8_t>(subtasks[i].task.depth - 1));
    if (box.width > 0) screen.frame().hit(box, kTickAction, value, fui::InputTouch);
  }
}

#endif  // CROSSPDA_PIM
