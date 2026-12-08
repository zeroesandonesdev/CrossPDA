#if CROSSPDA_PIM

#include "TaskViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimCategories.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>
#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>
#include <vector>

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
constexpr size_t kCategoryMax = 40;  // bytes typed for a new category

const char* repeatLabel(const pim::ui::RepeatChoice choice) {
  switch (choice) {
    case pim::ui::RepeatChoice::Daily:
      return tr(STR_PIM_REPEAT_DAILY);
    case pim::ui::RepeatChoice::Weekly:
      return tr(STR_PIM_REPEAT_WEEKLY);
    case pim::ui::RepeatChoice::Fortnightly:
      return tr(STR_PIM_REPEAT_FORTNIGHTLY);
    case pim::ui::RepeatChoice::Monthly:
      return tr(STR_PIM_REPEAT_MONTHLY);
    case pim::ui::RepeatChoice::Yearly:
      return tr(STR_PIM_REPEAT_YEARLY);
    case pim::ui::RepeatChoice::Other:
      return tr(STR_PIM_REPEAT_OTHER);
    default:
      return tr(STR_PIM_REPEAT_NONE);
  }
}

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
  const bool subtask = appSlot() == pim::ui::AppSlot::Tasks;
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput,
                                                           subtask ? tr(STR_PIM_NEW_SUBTASK) : tr(STR_PIM_NEW_TASK), "",
                                                           pim::ui::kTitleEditMax, InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: new task keyboard");
    return;
  }
  app.clearTapFlash();
  const pim::RecordId into = pim::ui::newItemNotebook(notebook, PIM_SERVICE.store());
  startActivityForResult(std::move(keyboard), [this, into, subtask](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::Item task;
    task.roles = pim::kRoleTask;
    task.notebook = into;
    if (!pim::ui::titleFromTyping(text.c_str(), text.size(), task.title)) return;
    pim::PimStore& store = PIM_SERVICE.store();
    if (!store.createItem(task)) {
      LOG_ERR("PIM", "Task not created: %u", static_cast<unsigned>(store.lastError()));
      return;
    }
    // Last among the subtasks. If this task went meanwhile, the new one stays a plain task.
    if (subtask && !store.addSubtask(item, task.id, pim::RecordId{})) LOG_ERR("PIM", "Not made a subtask");
    PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenTaskView, appSlot(), task.id);
  });
}

// Spec pim-item-screens "Details menu for settings and links"; each choice
// saves at once (design D28). Link is not here yet (design D27).
// A subtask has no Category: it is listed under its top task's (design D27).
void TaskViewScreen::onDetails() {
  static constexpr EditPart kParts[] = {EditPart::Title,  EditPart::DueDate,  EditPart::Priority,
                                        EditPart::Repeat, EditPart::Category, EditPart::AddNote};
  EditPart parts[6];
  const char* options[6];
  int count = 0;
  for (const EditPart part : kParts) {
    if (part == EditPart::Category && !topLevel) continue;
    parts[count] = part;
    options[count++] = partLabel(part);
  }
  std::vector<EditPart> shown(parts, parts + count);
  showOptions(tr(STR_DETAILS), options, count, 0, [this, shown](const int choice) {
    if (choice >= 0 && static_cast<size_t>(choice) < shown.size()) edit(shown[choice]);
  });
}

const char* TaskViewScreen::partLabel(const EditPart part) {
  switch (part) {
    case EditPart::Title:
      return tr(STR_PIM_TITLE);
    case EditPart::DueDate:
      return tr(STR_PIM_DUE_DATE);
    case EditPart::Priority:
      return tr(STR_PIM_PRIORITY);
    case EditPart::Repeat:
      return tr(STR_PIM_REPEAT);
    case EditPart::Category:
      return tr(STR_PIM_CATEGORY);
    case EditPart::AddNote:
      return tr(STR_PIM_ADD_NOTE);
  }
  return "";
}

// Spec "Task categories": the existing ones, New category..., No category.
void TaskViewScreen::editCategory() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::PimStore& store = PIM_SERVICE.store();
  pim::PVector<pim::RecordId> tags = pim::ui::categories(store);
  if (tags.size() > pim::ui::kMaxCategoriesShown) {
    LOG_INF("PIM", "%u categories not listed", static_cast<unsigned>(tags.size() - pim::ui::kMaxCategoriesShown));
    tags.resize(pim::ui::kMaxCategoriesShown);
  }
  const pim::RecordId current = pim::ui::categoryOf(store, item);
  // Short-lived: the popup copies the labels.
  std::vector<const char*> options;
  options.reserve(tags.size() + 2);
  int shown = static_cast<int>(tags.size()) + 1;  // No category
  for (const pim::RecordId& tag : tags) {
    if (tag == current) shown = static_cast<int>(options.size());
    options.push_back(store.tag(tag)->name.c_str());
  }
  options.push_back(tr(STR_PIM_NEW_CATEGORY));
  options.push_back(tr(STR_PIM_NO_CATEGORY));
  showOptions(tr(STR_PIM_CATEGORY), options.data(), static_cast<int>(options.size()), shown,
              [this, tags = std::move(tags)](const int choice) {
                if (choice < 0) return;
                const auto index = static_cast<size_t>(choice);
                if (index == tags.size()) {
                  typeCategory();
                  return;
                }
                if (index > tags.size() + 1 || !PIM_SERVICE.isOpen()) return;
                pim::PimStore& store = PIM_SERVICE.store();
                const pim::Tag* tag = index < tags.size() ? store.tag(tags[index]) : nullptr;
                if (index < tags.size() && !tag) return;  // gone meanwhile
                if (!pim::ui::setCategory(store, item, tag ? tag->name : pim::PString())) {
                  LOG_ERR("PIM", "Category not set");
                }
                load();
              });
}

void TaskViewScreen::typeCategory() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_PIM_NEW_CATEGORY), "",
                                                           kCategoryMax, InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: category keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::PString name;
    if (!pim::ui::titleFromTyping(text.c_str(), text.size(), name)) return;  // nothing typed
    if (!pim::ui::setCategory(PIM_SERVICE.store(), item, name)) LOG_ERR("PIM", "Category not set");
    load();
  });
}

void TaskViewScreen::edit(const EditPart part) {
  switch (part) {
    case EditPart::Title:
      editTitle();
      return;
    case EditPart::Category:
      editCategory();
      return;
    case EditPart::AddNote:
      addNote();
      return;
    case EditPart::DueDate:
      editDueDate();
      return;
    case EditPart::Priority: {
      char labels[5][32];
      const char* options[5];
      for (int i = 0; i < 5; ++i) {
        snprintf(labels[i], sizeof(labels[i]), tr(STR_PIM_PRIORITY_FORMAT), static_cast<unsigned>(i + 1));
        options[i] = labels[i];
      }
      showOptions(tr(STR_PIM_PRIORITY), options, 5, std::max(0, self.priority - 1), [this](const int choice) {
        if (choice < 0 || choice > 4) return;
        saveChange([choice](pim::Item& task) {
          task.priority = static_cast<uint8_t>(choice + 1);
          return true;
        });
      });
      return;
    }
    case EditPart::Repeat: {
      static constexpr pim::ui::RepeatChoice kChoices[] = {
          pim::ui::RepeatChoice::None,        pim::ui::RepeatChoice::Daily,   pim::ui::RepeatChoice::Weekly,
          pim::ui::RepeatChoice::Fortnightly, pim::ui::RepeatChoice::Monthly, pim::ui::RepeatChoice::Yearly,
          pim::ui::RepeatChoice::Other};
      // A rule set elsewhere is listed last and kept if chosen.
      const int count = repeat == pim::ui::RepeatChoice::Other ? 7 : 6;
      const char* options[7];
      int current = 0;
      for (int i = 0; i < count; ++i) {
        options[i] = repeatLabel(kChoices[i]);
        if (kChoices[i] == repeat) current = i;
      }
      showOptions(tr(STR_PIM_REPEAT), options, count, current, [this](const int choice) {
        if (choice < 0 || choice > 5) return;  // 6: keep the rule set elsewhere
        const pim::ui::RepeatChoice picked = kChoices[choice];
        const uint32_t now = today();
        saveChange([picked, now](pim::Item& task) { return pim::ui::setRepeat(task, picked, now); });
      });
      return;
    }
  }
}

void TaskViewScreen::editTitle() {
  std::string start(taskTitle.c_str(), taskTitle.size());
  const size_t limit = std::max(pim::ui::kTitleEditMax, start.size());
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_PIM_TITLE), std::move(start),
                                                           limit, InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: task keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string text = std::get<KeyboardResult>(result.data).text;
    saveChange([&text](pim::Item& task) { return pim::ui::titleFromTyping(text.c_str(), text.size(), task.title); });
  });
}

void TaskViewScreen::editDueDate() {
  // A repeating task counts from its due date, so it can't lose it.
  const bool canClear = repeat == pim::ui::RepeatChoice::None;
  const char* options[] = {tr(STR_PIM_TODAY), tr(STR_PIM_TOMORROW), tr(STR_PIM_IN_A_WEEK), tr(STR_PIM_OTHER_DATE),
                           tr(STR_PIM_NO_DUE_DATE)};
  showOptions(tr(STR_PIM_DUE_DATE), options, canClear ? 5 : 4, 0, [this](const int choice) {
    if (choice == 3) {
      typeDueDate();
      return;
    }
    static constexpr pim::ui::QuickDue kQuick[] = {pim::ui::QuickDue::Today, pim::ui::QuickDue::Tomorrow,
                                                   pim::ui::QuickDue::InAWeek, pim::ui::QuickDue::None,
                                                   pim::ui::QuickDue::None};
    if (choice < 0 || choice > 4) return;
    const uint32_t date = pim::ui::quickDueDate(kQuick[choice], today());
    if (choice != 4 && date == 0) return;  // today is unknown
    saveChange([date](pim::Item& task) {
      if (date == 0) {
        if (!task.repeatRule.empty()) return false;
        task.dueDate.reset();
      } else {
        task.dueDate = date;
        pim::ui::restartRepeat(task, today());
      }
      return true;
    });
  });
}

void TaskViewScreen::typeDueDate() {
  // Starts with the due date, or today, so the expected order shows.
  char start[pim::ui::kDateTextSize] = "";
  const uint32_t shown = dueDate != 0 ? dueDate : today();
  if (shown != 0) {
    pim::ui::formatDate(start, sizeof(start), shown, pim::ui::DateStyle::Numeric,
                        PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames);
  }
  auto keyboard =
      makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_PIM_DUE_DATE), start, 20, InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: date keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string text = std::get<KeyboardResult>(result.data).text;
    uint32_t date = 0;
    if (!pim::ui::parseTypedDate(text.c_str(), text.size(), PIM_SERVICE.settings().appearance.dateOrder, today(),
                                 date)) {
      char message[80];
      snprintf(message, sizeof(message), tr(STR_PIM_NOT_A_DATE_FORMAT), text.c_str());
      showMessage(tr(STR_PIM_DUE_DATE), message);
      return;
    }
    saveChange([date](pim::Item& task) {
      task.dueDate = date;
      pim::ui::restartRepeat(task, today());
      return true;
    });
  });
}

void TaskViewScreen::saveChange(const std::function<bool(pim::Item&)>& change) {
  pim::PimStore& store = PIM_SERVICE.store();
  pim::Item task;
  if (!PIM_SERVICE.isOpen() || !store.getItem(item, task) || task.trashedAt) {
    load();
    return;
  }
  if (!change(task)) return;
  if (!store.saveItem(task)) LOG_ERR("PIM", "Task not saved: %u", static_cast<unsigned>(store.lastError()));
  load();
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
    self->editTitle();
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
  if (categoryText[0]) {
    target.text(fui::Rect{left, y, width, bodyHeight}, categoryText, body);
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
