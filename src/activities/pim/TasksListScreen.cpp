#if CROSSPDA_PIM

#include "TasksListScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>
#include <PimTrash.h>

#include <algorithm>
#include <cstdio>

#include "PimListIcons.h"
#include "PimService.h"
#include "activities/util/KeyboardEntryActivity.h"

namespace fui = freeink::ui;

namespace {

enum ListAction : uint8_t { kNew, kSearch, kShow };
enum ShowChoice : int { kShowOpen, kShowAll, kSwapSort };

const fui::BitmapRef kLinkMark = fui::bitmapFromIcon(icon_pim_link_20);

constexpr int16_t kSide = 16;    // row padding at both ends
constexpr int16_t kIndent = 28;  // per subtask level
constexpr int16_t kBox = 24;
constexpr int16_t kGap = 10;

// Without a trusted clock the completion time is left out, not saved as 0.
void markDone(pim::Item& item, const bool done) {
  const int64_t now = PIM_SERVICE.nowMs();
  pim::setDone(item, done, now);
  if (now == 0) item.completedAt.reset();
}

int16_t boxLeft(const fui::Rect row, const uint8_t depth) {
  return static_cast<int16_t>(row.x + kSide + depth * kIndent);
}

}  // namespace

TasksListScreen::TasksListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimListScreen("PimTasks", renderer, mappedInput, pim::ui::AppSlot::Tasks) {}

const char* TasksListScreen::title() const { return tr(STR_PIM_TASKS); }

const char* TasksListScreen::emptyText() const {
  return showingOpen ? tr(STR_PIM_NO_OPEN_TASKS) : tr(STR_PIM_NO_TASKS);
}

void TasksListScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  app.on(kBoxAction, &TasksListScreen::onBoxEvent, this);
  loadTasks(true);
}

void TasksListScreen::onNotebookChanged() {
  {
    RenderLock lock;
    listTop = 0;
  }
  loadTasks(false);
}

const char* TasksListScreen::actionLabel(const uint8_t index) const {
  switch (index) {
    case kNew:
      return tr(STR_PIM_NEW);
    case kSearch:
      return tr(STR_SEARCH);
    default:
      return tr(STR_PIM_SHOW);
  }
}

bool TasksListScreen::actionEnabled(const uint8_t index) const {
  return index != kSearch;  // Search arrives with task 6.3
}

void TasksListScreen::onAction(const uint8_t index) {
  app.clearTapFlash();
  if (index == kNew && PIM_SERVICE.isOpen()) {
    auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_PIM_NEW_TASK), "",
                                                             pim::ui::kTitleEditMax, InputType::Text);
    if (!keyboard) {
      LOG_ERR("PIM", "OOM: new task keyboard");
      return;
    }
    startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
      if (result.isCancelled) return;
      const std::string& text = std::get<KeyboardResult>(result.data).text;
      pim::Item task;
      task.roles = pim::kRoleTask;
      task.notebook =
          pim::ui::newItemNotebook(PIM_SERVICE.currentNotebook(pim::ui::AppSlot::Tasks), PIM_SERVICE.store());
      if (!pim::ui::titleFromTyping(text.c_str(), text.size(), task.title)) return;  // nothing typed
      if (!PIM_SERVICE.store().createItem(task)) {
        LOG_ERR("PIM", "Task not created: %u", static_cast<unsigned>(PIM_SERVICE.store().lastError()));
        return;
      }
      // Shown in the list until the task view exists.
      loadTasks(false);
      for (uint32_t i = 0; i < rows.size(); ++i) {
        if (rows[i].task.id == task.id) {
          showRow(i);
          break;
        }
      }
    });
    return;
  }
  if (index != kShow) return;
  // The third choice names the sort not in use, so the popup shows both states.
  const bool byPriority = PIM_SERVICE.taskSort == pim::ui::TaskSort::Priority;
  const char* options[] = {tr(STR_PIM_OPEN_TASKS), tr(STR_PIM_ALL_TASKS),
                           byPriority ? tr(STR_PIM_SORT_DUE) : tr(STR_PIM_SORT_PRIORITY)};
  const int current = PIM_SERVICE.taskShow == pim::ui::TaskShow::Open ? kShowOpen : kShowAll;
  showOptions(tr(STR_PIM_SHOW), options, 3, current, [this, byPriority](const int choice) {
    switch (choice) {
      case kShowOpen:
        PIM_SERVICE.taskShow = pim::ui::TaskShow::Open;
        break;
      case kShowAll:
        PIM_SERVICE.taskShow = pim::ui::TaskShow::All;
        break;
      case kSwapSort:
        PIM_SERVICE.taskSort = byPriority ? pim::ui::TaskSort::DueDate : pim::ui::TaskSort::Priority;
        break;
      default:
        return;
    }
    {
      RenderLock lock;
      listTop = 0;
    }
    loadTasks(false);
  });
}

void TasksListScreen::loadTasks(const bool restorePage) {
  pim::PVector<Row> loaded;
  const bool open = PIM_SERVICE.taskShow == pim::ui::TaskShow::Open;
  if (PIM_SERVICE.isOpen()) {
    pim::PimStore& store = PIM_SERVICE.store();
    uint32_t today = 0;
    uint32_t seconds = 0;
    if (!PIM_SERVICE.localNow(today, seconds)) today = 0;
    const pim::PVector<pim::ui::TaskRow> tasks =
        pim::ui::taskRows(store, PIM_SERVICE.currentNotebook(pim::ui::AppSlot::Tasks), PIM_SERVICE.taskShow,
                          PIM_SERVICE.taskSort, today);
    loaded.reserve(tasks.size());
    const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
    for (const pim::ui::TaskRow& task : tasks) {
      const pim::ItemSummary* summary = store.summary(task.id);
      if (summary == nullptr) continue;
      Row row;
      row.task = task;
      row.title = summary->title;
      for (const pim::PimStore::LinkView& link : store.linksOf(task.id)) {
        if (link.type == pim::LinkType::Attached) row.linked = true;  // not tags or subtasks
      }
      if (task.due != 0) {
        char date[pim::ui::kDateTextSize];
        pim::ui::formatDate(date, sizeof(date), task.due, pim::ui::DateStyle::DayMonth, order,
                            pim::ui::kEnglishDateNames);
        if (task.missed) {
          snprintf(row.due, sizeof(row.due), tr(STR_PIM_MISSED_FORMAT), date);
        } else {
          snprintf(row.due, sizeof(row.due), "%s", date);
        }
      }
      if (task.progress.subtasks > 0) {
        snprintf(row.progress, sizeof(row.progress), "%u/%u", static_cast<unsigned>(task.progress.done),
                 static_cast<unsigned>(task.progress.subtasks));
      }
      loaded.push_back(std::move(row));
    }
  }
  {
    RenderLock lock;
    rows.swap(loaded);
    showingOpen = open;
    rowsChanged(restorePage);
  }
  requestUpdate();
}

// Opens nothing until the task view exists.
void TasksListScreen::onRow(const uint32_t /*index*/) {}

bool TasksListScreen::tickable(const pim::ui::TaskRow& task) {
  // A repeating task's next date waits for its missed one; an ended rule, or
  // an unknown date, leaves nothing to tick.
  return !task.repeating || (!task.waitsMissed && !task.done && !task.dateUnknown);
}

void TasksListScreen::tick(const uint32_t index) {
  if (!PIM_SERVICE.isOpen() || index >= rows.size()) return;
  const pim::ui::TaskRow task = rows[index].task;  // loadTasks() replaces the rows
  if (!tickable(task)) return;
  pim::PimStore& store = PIM_SERVICE.store();
  if (task.repeating) {
    uint32_t today = 0;
    uint32_t seconds = 0;
    if (!PIM_SERVICE.localNow(today, seconds)) return;  // "missed" needs today's date
    if (!store.handleTaskOccurrence(task.id, today, true)) LOG_ERR("PIM", "Occurrence not completed");
    loadTasks(false);
    return;
  }
  pim::Item item;
  if (!store.getItem(task.id, item)) return;
  const bool done = !item.done;
  markDone(item, done);
  if (!store.saveItem(item)) {
    LOG_ERR("PIM", "Task not saved: %u", static_cast<unsigned>(store.lastError()));
    return;
  }
  loadTasks(false);
  // Spec "Last subtask done": offer the parent, never tick it.
  if (!done || !pim::ui::lastOpenSubtask(store, task.id)) return;
  const pim::RecordId parent = store.parentOf(task.id);
  const pim::ItemSummary* summary = store.summary(parent);
  if (summary == nullptr) return;
  char title[48];
  pim::ui::shortTitle(summary->title.empty() ? tr(STR_PIM_UNTITLED) : summary->title.c_str(), title, sizeof(title),
                      40);
  char message[200];
  snprintf(message, sizeof(message), tr(STR_PIM_PARENT_DONE_FORMAT), title);
  confirmAction(
      "", message, tr(STR_PIM_MARK_DONE),
      [this, parent] {
        if (!PIM_SERVICE.isOpen()) return;
        pim::PimStore& store = PIM_SERVICE.store();
        const pim::ItemSummary* now = store.summary(parent);  // it may have changed meanwhile
        if (now == nullptr || now->is(pim::ItemSummary::kDone) || now->is(pim::ItemSummary::kRepeats)) return;
        pim::Item item;
        if (!store.getItem(parent, item)) return;
        markDone(item, true);
        if (!store.saveItem(item)) LOG_ERR("PIM", "Task not saved: %u", static_cast<unsigned>(store.lastError()));
        loadTasks(false);
      },
      tr(STR_PIM_LEAVE_OPEN));
}

void TasksListScreen::onBoxEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<TasksListScreen*>(user);
  const uint32_t count = self->listCount();
  if (!self->rowsReady() || event.value < 0 || count == 0) return;
  const uint32_t index = std::min(self->listTop, count - 1) + static_cast<uint32_t>(event.value);  // as drawn
  if (index < count) self->tick(index);
}

void TasksListScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const uint32_t count = listCount();
  if (count == 0) {
    PimListScreen::buildContent(screen, content);  // the empty text
    return;
  }
  const int16_t height = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  const uint32_t top = std::min(listTop, count - 1);
  const uint32_t end = std::min<uint32_t>(count, top + rowsPerPage());
  for (uint32_t i = top; i < end; ++i) {
    const auto value = static_cast<int16_t>(i - top);
    const fui::Rect rect{content.x, static_cast<int16_t>(content.y + value * height), content.width, height};
    drawRow(screen, rows[i], rect);
    screen.frame().hit(rect, kRowAction, value, fui::InputTouch);
    // Registered after the row, so it wins where they overlap.
    if (tickable(rows[i].task)) {
      const int16_t boxRight = static_cast<int16_t>(boxLeft(rect, rows[i].task.depth) + kBox + kGap);
      screen.frame().hit(fui::Rect{rect.x, rect.y, static_cast<int16_t>(boxRight - rect.x), rect.height}, kBoxAction,
                         value, fui::InputTouch);
    }
  }
}

void TasksListScreen::drawRow(UiScreen& screen, const Row& row, const fui::Rect rect) const {
  auto& target = screen.target();
  const fui::TextStyle body = screen.theme().bodyText;
  const fui::TextStyle small = screen.theme().smallText;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t smallHeight = target.lineHeight(small.font);
  const auto bodyY = static_cast<int16_t>(rect.y + (rect.height - bodyHeight) / 2);
  const auto smallY = static_cast<int16_t>(rect.y + (rect.height - smallHeight) / 2);
  const pim::ui::TaskRow& task = row.task;

  int16_t x = boxLeft(rect, task.depth);
  const fui::Rect box{x, static_cast<int16_t>(rect.y + (rect.height - kBox) / 2), kBox, kBox};
  target.stroke(box, fui::Paint::solid(fui::Color::Black), 2);
  if (task.done) {
    const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
    const fui::Point a{static_cast<int16_t>(box.x + 5), static_cast<int16_t>(box.y + kBox / 2)};
    const fui::Point b{static_cast<int16_t>(box.x + kBox / 2 - 1), static_cast<int16_t>(box.y + kBox - 6)};
    const fui::Point c{static_cast<int16_t>(box.x + kBox - 5), static_cast<int16_t>(box.y + 5)};
    target.line(a, b, 3, ink);
    target.line(b, c, 3, ink);
  }
  if (!tickable(task)) greyOut(box);
  x = static_cast<int16_t>(x + kBox + kGap);

  const char priority[2] = {static_cast<char>('0' + std::min<uint8_t>(task.priority, 9)), '\0'};
  target.text(fui::Rect{x, bodyY, 18, bodyHeight}, priority, body);
  x = static_cast<int16_t>(x + 18 + kGap);

  auto right = static_cast<int16_t>(rect.x + rect.width - kSide);
  const auto rightText = [&](const char* text) {
    const int16_t width = target.measureText(small.font, text, small).width;
    right = static_cast<int16_t>(right - width);
    target.text(fui::Rect{right, smallY, width, smallHeight}, text, small);
    right = static_cast<int16_t>(right - kGap - 4);
  };
  if (row.due[0]) rightText(row.due);
  if (row.progress[0]) rightText(row.progress);
  if (row.linked) {
    right = static_cast<int16_t>(right - kLinkMark.width);
    target.bitmap(fui::Rect{right, static_cast<int16_t>(rect.y + (rect.height - kLinkMark.height) / 2),
                            static_cast<int16_t>(kLinkMark.width), static_cast<int16_t>(kLinkMark.height)},
                  kLinkMark, fui::BitmapMode::Center);
    right = static_cast<int16_t>(right - kGap);
  }
  const char* title = row.title.empty() ? tr(STR_PIM_UNTITLED) : row.title.c_str();
  if (right > x) target.text(fui::Rect{x, bodyY, static_cast<int16_t>(right - x), bodyHeight}, title, body);
}

#endif  // CROSSPDA_PIM
