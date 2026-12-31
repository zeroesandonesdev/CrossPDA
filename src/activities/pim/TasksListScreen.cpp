#if CROSSPDA_PIM

#include "TasksListScreen.h"

#include <I18n.h>
#include <PimContacts.h>
#include <PimProjects.h>
#include <PimTrash.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "PimNavigation.h"
#include "PimService.h"

namespace fui = freeink::ui;

namespace {

enum ListAction : uint8_t { kNew, kSearch, kShow };
enum ShowChoice : int { kShowStatus, kShowRange, kSwapSort, kShowProject };
using ProjectShow = PimService::TaskProjectShow;
constexpr size_t kMaxProjects = 40;  // project lines in the Project popup, as kMaxListed in PimRecordScreen.cpp
constexpr size_t kProjectNameShown = 40;
constexpr size_t kCategoryShown = 24;  // "Category · Project" in the title bar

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

// The chosen project, or null with none chosen or when it is gone (trashed,
// deleted or hidden private), which goes back to All projects.
const pim::ItemSummary* chosenProjectOrReset(const pim::PimStore& store) {
  if (PIM_SERVICE.taskProjectShow != ProjectShow::Project) return nullptr;
  const pim::ItemSummary* project = store.summary(PIM_SERVICE.taskProject);
  if (project == nullptr || !project->has(pim::kRoleProject) || !store.listed(*project)) {
    PIM_SERVICE.taskProjectShow = ProjectShow::All;
    return nullptr;
  }
  return project;
}

void projectName(const pim::ItemSummary& project, char* out, const size_t size) {
  pim::ui::shortTitle(project.title.empty() ? tr(STR_PIM_UNTITLED) : project.title.c_str(), out, size,
                      kProjectNameShown);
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

const char* TasksListScreen::pickerLabel() const { return pickerText[0] != '\0' ? pickerText : categoryLabel(); }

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
// gives them the shown category, and they join the chosen project (D17).
void TasksListScreen::newTopTask() {
  const pim::PimStore& store = PIM_SERVICE.store();
  const pim::ItemSummary* project = chosenProjectOrReset(store);
  newTask(store.defaultNotebook(), pim::RecordId{}, project != nullptr ? project->id : pim::RecordId{},
          NewLink::JoinProject, true);
}

void TasksListScreen::onAction(const uint8_t index) {
  app.clearTapFlash();
  if (index == kSearch) {
    searchHere();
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
  char project[kProjectNameShown + 32];
  snprintf(status, sizeof(status), tr(STR_PIM_SHOWING_FORMAT), statusLabel(PIM_SERVICE.taskShow));
  snprintf(range, sizeof(range), tr(STR_PIM_DUE_SHOWN_FORMAT), rangeLabel(PIM_SERVICE.taskRange));
  char name[kProjectNameShown + 8];
  const pim::ItemSummary* chosen = PIM_SERVICE.isOpen() ? chosenProjectOrReset(PIM_SERVICE.store()) : nullptr;
  if (chosen != nullptr) {
    projectName(*chosen, name, sizeof(name));
  } else {
    snprintf(name, sizeof(name), "%s",
             PIM_SERVICE.taskProjectShow == ProjectShow::None ? tr(STR_PIM_NO_PROJECT) : tr(STR_PIM_ALL_PROJECTS));
  }
  snprintf(project, sizeof(project), tr(STR_PIM_PROJECT_SHOWN_FORMAT), name);
  const char* options[] = {status, range, byPriority ? tr(STR_PIM_SORT_DUE) : tr(STR_PIM_SORT_PRIORITY), project};
  showOptions(tr(STR_PIM_SHOW), options, 4, kShowStatus, [this, byPriority](const int choice) {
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
      case kShowProject:
        pickTaskProject();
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

// D17, D18: All projects, No project, then every project by name.
void TasksListScreen::pickTaskProject() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::PimStore& store = PIM_SERVICE.store();
  const pim::PVector<pim::RecordId> listed = pim::ui::projectList(store);
  pim::PVector<const pim::ItemSummary*> projects;
  projects.reserve(listed.size());
  for (const pim::RecordId& id : listed) projects.push_back(store.summary(id));
  // By name ignoring case, an empty one as "Untitled" (unlike Details >
  // Projects, which keeps the list's order). An insertion sort: a std::sort
  // costs about 1 KB of flash here, and there are few projects. Ties keep
  // the list's order.
  const pim::PString untitled(tr(STR_PIM_UNTITLED));
  const auto nameOf = [&untitled](const pim::ItemSummary* p) -> const pim::PString& {
    return p->title.empty() ? untitled : p->title;
  };
  for (size_t i = 1; i < projects.size(); ++i) {
    const pim::ItemSummary* project = projects[i];
    size_t at = i;
    for (; at > 0 && pim::ui::compareIgnoringCase(nameOf(project), nameOf(projects[at - 1])) < 0; --at) {
      projects[at] = projects[at - 1];
    }
    projects[at] = project;
  }
  const pim::ItemSummary* chosen = chosenProjectOrReset(store);
  if (projects.size() > kMaxProjects) {
    // The chosen project stays, last, so it can be marked.
    const auto at = std::find(projects.begin(), projects.end(), chosen);
    if (chosen != nullptr && at - projects.begin() >= static_cast<std::ptrdiff_t>(kMaxProjects)) {
      projects[kMaxProjects - 1] = chosen;
    }
    projects.resize(kMaxProjects);
  }
  pim::PVector<pim::RecordId> ids;
  ids.reserve(projects.size());
  std::vector<std::string> names;
  names.reserve(projects.size());
  int current = PIM_SERVICE.taskProjectShow == ProjectShow::None ? 1 : 0;
  for (const pim::ItemSummary* project : projects) {
    char name[kProjectNameShown + 8];
    projectName(*project, name, sizeof(name));
    if (project == chosen) current = static_cast<int>(names.size()) + 2;
    names.emplace_back(name);
    ids.push_back(project->id);
  }
  std::vector<const char*> options;
  options.reserve(names.size() + 2);
  options.push_back(tr(STR_PIM_ALL_PROJECTS));
  options.push_back(tr(STR_PIM_NO_PROJECT));
  for (const std::string& name : names) options.push_back(name.c_str());
  showOptions(tr(STR_PIM_PROJECTS), options.data(), static_cast<int>(options.size()), current,
              [this, ids = std::move(ids)](const int choice) {
                if (choice < 0 || static_cast<size_t>(choice) >= ids.size() + 2) return;
                PIM_SERVICE.taskProjectShow =
                    choice == 0 ? ProjectShow::All : (choice == 1 ? ProjectShow::None : ProjectShow::Project);
                if (choice >= 2) PIM_SERVICE.taskProject = ids[choice - 2];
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
  char picker[sizeof(pickerText)] = "";
  if (PIM_SERVICE.isOpen()) {
    pim::PimStore& store = PIM_SERVICE.store();
    uint32_t today = 0;
    uint32_t seconds = 0;
    if (!PIM_SERVICE.localNow(today, seconds)) today = 0;
    PIM_SERVICE.dropMissingCategory(pim::ui::AppSlot::Tasks);  // the category went: All
    const pim::ui::CategoryFilter& category = PIM_SERVICE.categoryFilter(pim::ui::AppSlot::Tasks);
    const pim::ui::TaskSort sort = PIM_SERVICE.taskSort;
    // The members are read on each load (a change, a sync), never per page.
    const pim::ItemSummary* project = chosenProjectOrReset(store);
    // Both parts of "Category · Project" show, each cut on a character.
    char shownCategory[kCategoryShown + 8];
    pim::ui::shortTitle(categoryLabel(), shownCategory, sizeof(shownCategory), kCategoryShown);
    pim::PVector<pim::ui::TaskRow> tasks;
    if (project != nullptr) {
      tasks = pim::ui::memberTaskRows(store, pim::ui::projectMembers(store, project->id), status, sort, today, category,
                                      range);
      char name[kProjectNameShown + 8];
      projectName(*project, name, sizeof(name));
      snprintf(picker, sizeof(picker), tr(STR_PIM_CATEGORY_PROJECT_FORMAT), shownCategory, name);
    } else if (PIM_SERVICE.taskProjectShow == ProjectShow::None) {
      tasks =
          pim::ui::nonMemberTaskRows(store, pim::ui::anyProjectMembers(store), status, sort, today, category, range);
      snprintf(picker, sizeof(picker), tr(STR_PIM_CATEGORY_PROJECT_FORMAT), shownCategory, tr(STR_PIM_NO_PROJECT));
    } else {
      tasks = pim::ui::taskRows(store, pim::RecordId{}, status, sort, today, category, range);
    }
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
    memcpy(pickerText, picker, sizeof(pickerText));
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
