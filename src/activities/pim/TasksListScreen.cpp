#if CROSSPDA_PIM

#include "TasksListScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimCategories.h>
#include <PimNoteEdit.h>

#include <algorithm>
#include <cstdio>
#include <vector>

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

const char* TasksListScreen::pickerLabel() const {
  switch (PIM_SERVICE.taskCategory().kind) {
    case pim::ui::CategoryFilter::Kind::Category:
      return PIM_SERVICE.taskCategoryName().c_str();
    case pim::ui::CategoryFilter::Kind::None:
      return tr(STR_PIM_NO_CATEGORY);
    case pim::ui::CategoryFilter::Kind::All:
      break;
  }
  return tr(STR_PIM_ALL);
}

// The category filter (spec "Task categories"): All, each category, No category.
void TasksListScreen::onNotebookPicker() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::PimStore& store = PIM_SERVICE.store();
  pim::PVector<pim::RecordId> tags = pim::ui::categories(store);
  if (tags.size() > pim::ui::kMaxCategoriesShown) {
    LOG_INF("PIM", "%u categories not listed", static_cast<unsigned>(tags.size() - pim::ui::kMaxCategoriesShown));
    tags.resize(pim::ui::kMaxCategoriesShown);
  }
  // Short-lived: the popup copies the labels.
  std::vector<const char*> options;
  options.reserve(tags.size() + 2);
  options.push_back(tr(STR_PIM_ALL));
  const pim::ui::CategoryFilter& shown = PIM_SERVICE.taskCategory();
  int current = 0;
  for (const pim::RecordId& tag : tags) {
    if (shown.kind == pim::ui::CategoryFilter::Kind::Category && shown.tag == tag)
      current = static_cast<int>(options.size());
    options.push_back(store.tag(tag)->name.c_str());
  }
  if (shown.kind == pim::ui::CategoryFilter::Kind::None) current = static_cast<int>(options.size());
  options.push_back(tr(STR_PIM_NO_CATEGORY));
  showOptions(tr(STR_PIM_CATEGORY), options.data(), static_cast<int>(options.size()), current,
              [this, tags = std::move(tags)](const int choice) {
                pim::ui::CategoryFilter filter;
                if (choice < 0 || static_cast<size_t>(choice) > tags.size() + 1) return;
                if (choice == static_cast<int>(tags.size()) + 1) {
                  filter.kind = pim::ui::CategoryFilter::Kind::None;
                } else if (choice > 0) {
                  filter.kind = pim::ui::CategoryFilter::Kind::Category;
                  filter.tag = tags[choice - 1];
                }
                PIM_SERVICE.pickTaskCategory(filter);
                onNotebookChanged();
              });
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

void TasksListScreen::newTopTask() {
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
    pim::PimStore& store = PIM_SERVICE.store();
    task.notebook = store.defaultNotebook();                                       // Tasks shows every notebook
    if (!pim::ui::titleFromTyping(text.c_str(), text.size(), task.title)) return;  // nothing typed
    if (!store.createItem(task)) {
      LOG_ERR("PIM", "Task not created: %u", static_cast<unsigned>(store.lastError()));
      return;
    }
    // Spec "Task categories": a task made while a category is shown gets it.
    const pim::ui::CategoryFilter& shown = PIM_SERVICE.taskCategory();
    if (shown.kind == pim::ui::CategoryFilter::Kind::Category &&
        !pim::ui::setCategory(store, task.id, PIM_SERVICE.taskCategoryName())) {
      LOG_ERR("PIM", "Category not set");
    }
    PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenTaskView, pim::ui::AppSlot::Tasks, task.id);
  });
}

void TasksListScreen::onAction(const uint8_t index) {
  app.clearTapFlash();
  if (index == kSearch) {
    startSearch(searchRoleOf(appSlot()));
    return;
  }
  if (index == kNew && PIM_SERVICE.isOpen()) {
    // Tasks shows every notebook: new tasks go in the default one.
    // A copy keeps the template's category; without one it gets the shown
    // category, as a typed task does (owner 2026-12-10).
    offerTemplates(
        pim::kRoleTask, tr(STR_PIM_NEW_TASK), {PIM_SERVICE.store().defaultNotebook()}, [this] { newTopTask(); },
        [](const pim::RecordId& made) {
          pim::PimStore& store = PIM_SERVICE.store();
          if (PIM_SERVICE.taskCategory().kind != pim::ui::CategoryFilter::Kind::Category ||
              !pim::isZeroId(pim::ui::categoryOf(store, made))) {
            return;
          }
          if (!pim::ui::setCategory(store, made, PIM_SERVICE.taskCategoryName())) LOG_ERR("PIM", "Category not set");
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
    const pim::ui::CategoryFilter& shown = PIM_SERVICE.taskCategory();
    if (shown.kind == pim::ui::CategoryFilter::Kind::Category && !store.tag(shown.tag)) {
      PIM_SERVICE.pickTaskCategory(pim::ui::CategoryFilter{});  // the category went: All
    }
    const pim::PVector<pim::ui::TaskRow> tasks = pim::ui::taskRows(
        store, pim::RecordId{}, PIM_SERVICE.taskShow, PIM_SERVICE.taskSort, today, PIM_SERVICE.taskCategory());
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
