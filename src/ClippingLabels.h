#pragma once

#include <I18n.h>

// The words for clippings. Organiser builds call them highlights (spec
// pim-books "Highlights replace clippings"); the clippings are the same.
namespace clippingLabels {
#if CROSSPDA_PIM
inline constexpr StrId kCreate = StrId::STR_PIM_HIGHLIGHT;
inline constexpr StrId kView = StrId::STR_PIM_HIGHLIGHTS;
inline constexpr StrId kList = StrId::STR_PIM_HIGHLIGHTS;
inline constexpr StrId kNone = StrId::STR_PIM_NO_HIGHLIGHTS;
inline constexpr StrId kRemoved = StrId::STR_PIM_HIGHLIGHT_REMOVED;
inline constexpr StrId kDeleteFailed = StrId::STR_PIM_HIGHLIGHT_DELETE_FAILED;
inline constexpr StrId kDeleteConfirm = StrId::STR_PIM_DELETE_HIGHLIGHT_CONFIRM;
inline constexpr StrId kSync = StrId::STR_PIM_SYNC_HIGHLIGHTS;
inline constexpr StrId kSyncing = StrId::STR_PIM_SYNCING_HIGHLIGHTS;
inline constexpr StrId kSyncFailed = StrId::STR_PIM_HIGHLIGHT_SYNC_FAILED;
#else
inline constexpr StrId kCreate = StrId::STR_SAVE_CLIPPING;
inline constexpr StrId kView = StrId::STR_VIEW_CLIPPINGS;
inline constexpr StrId kList = StrId::STR_CLIPPINGS;
inline constexpr StrId kNone = StrId::STR_NO_CLIPPINGS;
inline constexpr StrId kRemoved = StrId::STR_CLIPPING_REMOVED;
inline constexpr StrId kDeleteFailed = StrId::STR_CLIPPING_DELETE_FAILED;
inline constexpr StrId kDeleteConfirm = StrId::STR_DELETE_CLIPPING_CONFIRM;
inline constexpr StrId kSync = StrId::STR_SYNC_CLIPPINGS;
inline constexpr StrId kSyncing = StrId::STR_SYNCING_CLIPPINGS;
inline constexpr StrId kSyncFailed = StrId::STR_CLIPPING_SYNC_FAILED;
#endif
}  // namespace clippingLabels
