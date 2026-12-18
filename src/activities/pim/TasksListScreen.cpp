#if CROSSPDA_PIM

#include "TasksListScreen.h"

#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <iterator>

#include "PimNavigation.h"
#include "PimService.h"

namespace fui = freeink::ui;

namespace {

enum ListAction : uint8_t { kNew, kSearch, kShow };
enum ShowChoice : int { kShowStatus, kShowRange, kSwapSort };

// In the popups' order.
constexpr pim::ui::TaskShow kStatuses[] = {pim::ui::TaskShow::Open, pim::ui::TaskShow::Completed,
                                           pim::ui::TaskShow::All};
constexpr pim::ui::TaskRange kRanges[] = {pim::ui::TaskRange::Any, pim::ui::TaskRange::Last30Days,
                                          pim::ui::TaskRange::Next30Days};

const char* statusLabel(const pim::ui::TaskShow show) {
  switch (show) {
    case pim::ui::TaskShow::Completed:
      return tr(STR_PIM_COMPLETED_TASKS);
    case pim::ui::TaskShow::All:
      return tr(STR_PIM_ALL_TASKS);
    default:
      return tr(STR_PIM_OPEN_TASKS);
  }
}

const char* rangeLabel(const pim::ui::TaskRange range) {
  switch (range) {
    case pim::ui::TaskRange::Last30Days:
      return tr(STR_PIM_LAST_30_DAYS);
    case pim::ui::TaskRange::Next30Days:
      return tr(STR_PIM_NEXT_30_DAYS);
    default:
      return tr(STR_PIM_ANY_DATE);
  }
}

}  // namespace

TasksListScreen::TasksListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimListScreen("PimTasks", renderer, mappedInput, pim::ui::AppSlot::Tasks) {}

const char* TasksListScreen::title() const { return tr(STR_PIM_TASKS); }

const char* TasksListScreen::emptyText() const {
  if (shownRange != pim::ui::TaskRange::Any) return tr(STR_PIM_NO_TASKS_IN_DATES);
  switch (shownStatus) {
    case pim::ui::TaskShow::Open:
      return tr(STR_PIM_NO_OPEN_TASKS);
    case pim::ui::TaskShow::Completed:
      return tr(STR_PIM_NO_COMPLETED_TASKS);
    default:
      return tr(STR_PIM_NO_TASKS);
  }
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

const char* TasksListScreen::pickerLabel() const { return categoryLabel(); }

// The category filter (spec "Categories in every app").
void TasksListScreen::onNotebookPicker() { pickCategoryFilter(); }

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

// Every notebook is shown, so new tasks go to the default one; newTask()
// gives them the shown category.
void TasksListScreen::newTopTask() { newTask(PIM_SERVICE.store().defaultNotebook()); }

void TasksListScreen::onAction(const uint8_t index) {
  app.clearTapFlash();
  if (index == kSearch) {
    startSearch(searchRoleOf(appSlot()));
    return;
  }
  if (index == kNew && PIM_SERVICE.isOpen()) {
    newTopTask();  // the keyboard for its title at once (owner 2026-12-14)
    return;
  }
  if (index != kShow) return;
  // Each row names what is shown now; the third names the sort not in use.
  const bool byPriority = PIM_SERVICE.taskSort == pim::ui::TaskSort::Priority;
  char status[64];
  char range[64];
  snprintf(status, sizeof(status), tr(STR_PIM_SHOWING_FORMAT), statusLabel(PIM_SERVICE.taskShow));
  snprintf(range, sizeof(range), tr(STR_PIM_DUE_SHOWN_FORMAT), rangeLabel(PIM_SERVICE.taskRange));
  const char* options[] = {status, range, byPriority ? tr(STR_PIM_SORT_DUE) : tr(STR_PIM_SORT_PRIORITY)};
  showOptions(tr(STR_PIM_SHOW), options, 3, kShowStatus, [this, byPriority](const int choice) {
    switch (choice) {
      case kShowStatus:
        pickTaskShow();
        return;
      case kShowRange:
        pickTaskRange();
        return;
      case kSwapSort:
        PIM_SERVICE.taskSort = byPriority ? pim::ui::TaskSort::DueDate : pim::ui::TaskSort::Priority;
        showChanged();
        return;
      default:
        return;
    }
  });
}

void TasksListScreen::pickTaskShow() {
  const char* options[std::size(kStatuses)];
  int current = 0;
  for (size_t i = 0; i < std::size(kStatuses); ++i) {
    options[i] = statusLabel(kStatuses[i]);
    if (kStatuses[i] == PIM_SERVICE.taskShow) current = static_cast<int>(i);
  }
  showOptions(tr(STR_PIM_SHOW), options, static_cast<int>(std::size(kStatuses)), current, [this](const int choice) {
    if (choice < 0 || static_cast<size_t>(choice) >= std::size(kStatuses)) return;
    PIM_SERVICE.taskShow = kStatuses[choice];
    showChanged();
  });
}

void TasksListScreen::pickTaskRange() {
  const char* options[std::size(kRanges)];
  int current = 0;
  for (size_t i = 0; i < std::size(kRanges); ++i) {
    options[i] = rangeLabel(kRanges[i]);
    if (kRanges[i] == PIM_SERVICE.taskRange) current = static_cast<int>(i);
  }
  showOptions(tr(STR_PIM_DUE_DATE), options, static_cast<int>(std::size(kRanges)), current, [this](const int choice) {
    if (choice < 0 || static_cast<size_t>(choice) >= std::size(kRanges)) return;
    PIM_SERVICE.taskRange = kRanges[choice];
    showChanged();
  });
}

void TasksListScreen::showChanged() {
  {
    RenderLock lock;
    listTop = 0;
  }
  loadTasks(false);
}

void TasksListScreen::loadTasks(const bool restorePage) {
  pim::PVector<TaskRowView> loaded;
  const pim::ui::TaskShow status = PIM_SERVICE.taskShow;
  const pim::ui::TaskRange range = PIM_SERVICE.taskRange;
  if (PIM_SERVICE.isOpen()) {
    pim::PimStore& store = PIM_SERVICE.store();
    uint32_t today = 0;
    uint32_t seconds = 0;
    if (!PIM_SERVICE.localNow(today, seconds)) today = 0;
    PIM_SERVICE.dropMissingCategory(pim::ui::AppSlot::Tasks);  // the category went: All
    const pim::PVector<pim::ui::TaskRow> tasks =
        pim::ui::taskRows(store, pim::RecordId{}, PIM_SERVICE.taskShow, PIM_SERVICE.taskSort, today,
                          PIM_SERVICE.categoryFilter(pim::ui::AppSlot::Tasks), range);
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
    shownStatus = status;
    shownRange = range;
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
