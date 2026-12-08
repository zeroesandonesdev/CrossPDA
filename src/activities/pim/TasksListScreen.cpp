#if CROSSPDA_PIM

#include "TasksListScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>

#include <algorithm>
#include <cstdio>

#include "PimNavigation.h"
#include "PimService.h"
#include "activities/util/KeyboardEntryActivity.h"

namespace fui = freeink::ui;

namespace {

enum ListAction : uint8_t { kNew, kSearch, kShow };
enum ShowChoice : int { kShowOpen, kShowAll, kSwapSort };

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
      PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenTaskView, pim::ui::AppSlot::Tasks, task.id);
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
  pim::PVector<TaskRowView> loaded;
  const bool open = PIM_SERVICE.taskShow == pim::ui::TaskShow::Open;
  if (PIM_SERVICE.isOpen()) {
    pim::PimStore& store = PIM_SERVICE.store();
    uint32_t today = 0;
    uint32_t seconds = 0;
    if (!PIM_SERVICE.localNow(today, seconds)) today = 0;
    const pim::PVector<pim::ui::TaskRow> tasks = pim::ui::taskRows(
        store, PIM_SERVICE.currentNotebook(pim::ui::AppSlot::Tasks), PIM_SERVICE.taskShow, PIM_SERVICE.taskSort, today);
    loaded.reserve(tasks.size());
    const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
    for (const pim::ui::TaskRow& task : tasks) {
      TaskRowView row;
      if (fillTaskRow(store, task, order, row)) loaded.push_back(std::move(row));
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

void TasksListScreen::onRow(const uint32_t index) {
  if (index >= rows.size()) return;
  app.clearTapFlash();
  PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenTaskView, pim::ui::AppSlot::Tasks,
                          rows[index].task.id);
}

void TasksListScreen::tick(const uint32_t index) {
  if (index >= rows.size()) return;
  tickTask(rows[index].task, [this] { loadTasks(false); });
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
    // Registered first, so the tick box registered after it wins where they overlap.
    screen.frame().hit(rect, kRowAction, value, fui::InputTouch);
    const fui::Rect box = drawTaskRow(*this, screen, rows[i], rect, rows[i].task.depth);
    if (box.width > 0) screen.frame().hit(box, kBoxAction, value, fui::InputTouch);
  }
}

#endif  // CROSSPDA_PIM
