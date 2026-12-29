#if CROSSPDA_PIM

#include "ProjectText.h"

#include <I18n.h>
#include <PimDateFormat.h>
#include <PimProjects.h>

#include <cstdio>

#include "PimService.h"

namespace project_text {

const char* statusText(const pim::ProjectStatus status) {
  switch (status) {
    case pim::ProjectStatus::InProgress:
      return tr(STR_PIM_PROJECT_IN_PROGRESS);
    case pim::ProjectStatus::Done:
      return tr(STR_PIM_PROJECT_DONE);
    case pim::ProjectStatus::NotStarted:
      break;
  }
  return tr(STR_PIM_PROJECT_NOT_STARTED);
}

const char* priorityText(const pim::ProjectPriority priority) {
  switch (priority) {
    case pim::ProjectPriority::High:
      return tr(STR_PIM_PROJECT_HIGH);
    case pim::ProjectPriority::Low:
      return tr(STR_PIM_PROJECT_LOW);
    case pim::ProjectPriority::Medium:
      break;
  }
  return tr(STR_PIM_PROJECT_MEDIUM);
}

void dateText(const uint32_t date, const char* none, char* out, const size_t size) {
  if (date == 0) {
    snprintf(out, size, "%s", none);
    return;
  }
  pim::ui::formatDate(out, size, date, pim::ui::DateStyle::Date, PIM_SERVICE.settings().appearance.dateOrder,
                      pim::ui::kEnglishDateNames);
}

void rowText(const pim::ItemSummary& project, char* out, const size_t size) {
  const pim::ui::ProjectRowLabels labels{
      {statusText(pim::ProjectStatus::NotStarted), statusText(pim::ProjectStatus::InProgress),
       statusText(pim::ProjectStatus::Done)},
      tr(STR_PIM_PROJECT_NO_TARGET),
      tr(STR_PIM_PROJECT_ROW_FORMAT)};
  pim::ui::projectRowText(project, labels, PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames, out,
                          size);
}

}  // namespace project_text

#endif  // CROSSPDA_PIM
