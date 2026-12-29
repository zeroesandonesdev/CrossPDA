#pragma once

#if CROSSPDA_PIM

#include <PimStore.h>

#include <cstddef>
#include <cstdint>

// A project's status, priority and dates as the Projects list, search and
// the Project view show them (pim-projects design D11).
namespace project_text {

const char* statusText(pim::ProjectStatus status);
const char* priorityText(pim::ProjectPriority priority);
// `date` (YYYYMMDD) in the user's date order, "6 Dec 2025"; 0 gives `none`.
void dateText(uint32_t date, const char* none, char* out, size_t size);
// A row's detail from the summary alone: the status, then the target date
// or "No target" (pim::ui::projectRowText()).
void rowText(const pim::ItemSummary& project, char* out, size_t size);

}  // namespace project_text

#endif  // CROSSPDA_PIM
