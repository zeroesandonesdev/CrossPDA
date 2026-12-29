#if CROSSPDA_PIM

#include "SearchResultsScreen.h"

#include <I18n.h>
#include <PimTrash.h>

#include <cstdio>

#include "PimNavigation.h"
#include "PimRecordScreen.h"
#include "PimService.h"
#include "ProjectText.h"

namespace fui = freeink::ui;

namespace {

const char* groupName(const uint8_t role) {
  switch (role) {
    case pim::kRoleNote:
      return tr(STR_PIM_NOTES);
    case pim::kRoleTask:
      return tr(STR_PIM_TASKS);
    case pim::kRoleEvent:
      return tr(STR_PIM_EVENTS);
    case pim::kRoleProject:
      return tr(STR_PIM_PROJECTS);
    default:
      return tr(STR_PIM_CONTACTS);
  }
}

}  // namespace

SearchResultsScreen::SearchResultsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         const pim::ui::AppSlot app)
    : PimListScreen("PimSearch", renderer, mappedInput, app) {}

const char* SearchResultsScreen::emptyText() const { return tr(STR_PIM_NOTHING_FOUND); }

void SearchResultsScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  const pim::PString& query = PIM_SERVICE.searchQuery();
  // On the loop task, again after each Back: bodies in the cache are quick,
  // bodies only on the card are read one by one (D34).
  pim::PVector<pim::ui::SearchRow> found;
  if (PIM_SERVICE.isOpen() && !query.empty()) {
    const uint8_t first = PIM_SERVICE.searchFirstRole();
    found = pim::ui::searchRows(PIM_SERVICE.store(), query, first, kMaxResults, PIM_SERVICE.searchOnlyFirst());
  }
  pim::PVector<ProjectDetail> projectDetails;
  uint32_t from = 0;
  for (uint32_t i = 0; i < found.size(); ++i) {
    if (found[i].heading || found[i].role != pim::kRoleProject) continue;
    if (projectDetails.empty()) from = i;
    const pim::ItemSummary* summary = PIM_SERVICE.store().summary(found[i].id);
    ProjectDetail detail{};
    if (summary != nullptr) project_text::rowText(*summary, detail.text, sizeof(detail.text));
    projectDetails.push_back(detail);
  }
  char shown[40];
  pim::ui::shortTitle(query.c_str(), shown, sizeof(shown), 30);  // cut on a character boundary
  {
    RenderLock lock;
    snprintf(heading, sizeof(heading), tr(STR_PIM_SEARCH_FORMAT), shown);
    rows.swap(found);
    details.swap(projectDetails);
    projectsFrom = from;
    rowsChanged(true);
  }
  requestUpdate();
}

pim::RecordId SearchResultsScreen::pageAnchor(const uint32_t top) const {
  // A heading has no record: the item under it (on the same page) stands in.
  if (rows[top].heading && top + 1 < rows.size()) return rows[top + 1].id;
  return rows[top].id;
}

void SearchResultsScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  const pim::ui::SearchRow& row = rows[index];
  if (row.heading) {
    item.label = groupName(row.role);
    item.isHeader = true;
    return;
  }
  item.label = row.title.empty() ? tr(STR_PIM_UNTITLED) : row.title.c_str();
  if (row.role == pim::kRoleProject && index >= projectsFrom && index - projectsFrom < details.size()) {
    item.value = details[index - projectsFrom].text;
  }
}

void SearchResultsScreen::onRow(const uint32_t index) {
  if (index >= rows.size() || rows[index].heading) return;
  app.clearTapFlash();
  const pim::ui::SearchRow& row = rows[index];
  PimNavigation::openItem(renderer, mappedInput, PimRecordScreen::viewOf(row.role), appSlot(), row.id);
}

const char* SearchResultsScreen::actionLabel(uint8_t /*index*/) const { return tr(STR_PIM_SEARCH_AGAIN); }

void SearchResultsScreen::onAction(uint8_t /*index*/) { startSearch(PIM_SERVICE.searchFirstRole(), true); }

#endif  // CROSSPDA_PIM
