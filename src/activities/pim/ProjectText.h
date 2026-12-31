#pragma once

#if CROSSPDA_PIM

#include <PimStore.h>

#include <cstddef>
#include <cstdint>

// A project's dates as the Projects list, search and the Project view show
// them (pim-projects design D11, D18).
namespace project_text {

// `date` (YYYYMMDD) in the user's date order, "6 Dec 2025"; 0 gives `none`.
void dateText(uint32_t date, const char* none, char* out, size_t size);
// A row's detail from the summary alone: "Target: 30 Sep 2025" or "No target".
void rowText(const pim::ItemSummary& project, char* out, size_t size);

}  // namespace project_text

#endif  // CROSSPDA_PIM
