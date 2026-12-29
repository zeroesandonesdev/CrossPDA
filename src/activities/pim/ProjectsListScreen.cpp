#if CROSSPDA_PIM

#include "ProjectsListScreen.h"

#include <I18n.h>

#include <algorithm>
#include <iterator>

#include "PimNavigation.h"
#include "PimService.h"
#include "ProjectText.h"

namespace fui = freeink::ui;

namespace {

enum ListAction : uint8_t { kNew, kSearch, kShow };
constexpr pim::ui::ProjectShow kShows[] = {pim::ui::ProjectShow::Open, pim::ui::ProjectShow::All,
                                           pim::ui::ProjectShow::Done};

const char* showLabel(const pim::ui::ProjectShow show) {
  switch (show) {
    case pim::ui::ProjectShow::All:
      return tr(STR_PIM_ALL_PROJECTS);
    case pim::ui::ProjectShow::Done:
      return tr(STR_PIM_DONE_PROJECTS);
    case pim::ui::ProjectShow::Open:
      break;
  }
  return tr(STR_PIM_OPEN_PROJECTS);
}

}  // namespace

ProjectsListScreen::ProjectsListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimListScreen("PimProjects", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* ProjectsListScreen::title() const { return tr(STR_PIM_PROJECTS); }

const char* ProjectsListScreen::emptyText() const {
  return shown == pim::ui::ProjectShow::Done ? tr(STR_PIM_NO_DONE_PROJECTS) : tr(STR_PIM_NO_OPEN_PROJECTS);
}

void ProjectsListScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  loadProjects(true);
}

void ProjectsListScreen::loadProjects(const bool restorePage) {
  const pim::ui::ProjectShow show = PIM_SERVICE.projectShow;
  pim::PVector<ProjectRowView> loaded;
  bool any = false;
  if (PIM_SERVICE.isOpen()) {
    const pim::PimStore& store = PIM_SERVICE.store();
    const pim::PVector<pim::RecordId> ids = pim::ui::projectList(store, show);
    loaded.resize(ids.size());
    for (size_t i = 0; i < ids.size(); ++i) {
      const pim::ItemSummary& summary = *store.summary(ids[i]);
      loaded[i].id = ids[i];
      loaded[i].name = summary.title;
      project_text::rowText(summary, loaded[i].detail, sizeof(loaded[i].detail));
    }
    any = !loaded.empty() || !store.itemsWithRole(pim::kRoleProject).empty();
  }
  {
    RenderLock lock;
    rows.swap(loaded);  // the old rows are freed after the lock, below
    shown = show;
    anyProject = any;
    rowsChanged(restorePage);
  }
  requestUpdate();
}

void ProjectsListScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  const ProjectRowView& row = rows[index];
  item.label = row.name.empty() ? tr(STR_PIM_UNTITLED) : row.name.c_str();
  if (row.detail[0] != '\0') item.value = row.detail;
}

void ProjectsListScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  if (!rows.empty() || anyProject) {
    PimListScreen::buildContent(screen, content);
    return;
  }
  // No projects at all (D11): "No projects yet" and how to start one.
  fui::TextStyle style = screen.theme().bodyText;
  style.align = fui::TextAlign::Center;
  fui::TextStyle hint = screen.theme().smallText;
  hint.align = fui::TextAlign::Center;
  auto& target = screen.target();
  const int16_t line = target.lineHeight(style.font);
  const int16_t hintLine = target.lineHeight(hint.font);
  const auto y = static_cast<int16_t>(content.y + (content.height - line - hintLine) / 2);
  target.text(fui::Rect{content.x, y, content.width, line}, tr(STR_PIM_NO_PROJECTS), style);
  target.text(fui::Rect{content.x, static_cast<int16_t>(y + line), content.width, hintLine},
              tr(STR_PIM_NO_PROJECTS_HINT), hint);
}

void ProjectsListScreen::onRow(const uint32_t index) {
  app.clearTapFlash();
  PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenProjectView, appSlot(), rows[index].id);
}

const char* ProjectsListScreen::actionLabel(const uint8_t index) const {
  switch (index) {
    case kNew:
      return tr(STR_PIM_NEW);
    case kSearch:
      return tr(STR_SEARCH);
    default:
      return tr(STR_PIM_SHOW);
  }
}

void ProjectsListScreen::onAction(const uint8_t index) {
  app.clearTapFlash();
  switch (index) {
    case kNew:
      newProject([this](const pim::RecordId& id) {
        PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenProjectView, appSlot(), id);
      });
      return;
    case kSearch:
      searchHere();
      return;
    case kShow:
      pickShow();
      return;
    default:
      return;
  }
}

void ProjectsListScreen::pickShow() {
  const char* options[std::size(kShows)];
  int current = 0;
  for (size_t i = 0; i < std::size(kShows); ++i) {
    options[i] = showLabel(kShows[i]);
    if (kShows[i] == PIM_SERVICE.projectShow) current = static_cast<int>(i);
  }
  showOptions(tr(STR_PIM_SHOW), options, static_cast<int>(std::size(kShows)), current, [this](const int choice) {
    if (choice < 0 || static_cast<size_t>(choice) >= std::size(kShows)) return;
    PIM_SERVICE.projectShow = kShows[choice];
    {
      RenderLock lock;
      listTop = 0;
    }
    loadProjects(false);
  });
}

#endif  // CROSSPDA_PIM
