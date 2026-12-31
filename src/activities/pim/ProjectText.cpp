#if CROSSPDA_PIM

#include "ProjectText.h"

#include <I18n.h>
#include <PimDateFormat.h>

#include <cstdio>

#include "PimService.h"

namespace project_text {

void dateText(const uint32_t date, const char* none, char* out, const size_t size) {
  if (date == 0) {
    snprintf(out, size, "%s", none);
    return;
  }
  pim::ui::formatDate(out, size, date, pim::ui::DateStyle::Date, PIM_SERVICE.settings().appearance.dateOrder,
                      pim::ui::kEnglishDateNames);
}

void rowText(const pim::ItemSummary& project, char* out, const size_t size) {
  const uint32_t target = project.targetDate();
  if (target == 0) {
    snprintf(out, size, "%s", tr(STR_PIM_PROJECT_NO_TARGET));
    return;
  }
  char date[pim::ui::kDateTextSize];
  dateText(target, "", date, sizeof(date));
  snprintf(out, size, tr(STR_PIM_PROJECT_TARGET_FORMAT), date);  // "Target: 30 Sep 2025"
}

}  // namespace project_text

#endif  // CROSSPDA_PIM
