#if CROSSPDA_PIM

#include "TrashScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimTrash.h>

#include <ctime>

#include "PimService.h"

namespace fui = freeink::ui;

namespace {

enum TrashAction : uint8_t { kRestore, kDeleteNow, kEmpty };

// "8 Dec" in the user's date order, or "" if the time is unknown.
void formatDeleted(const int64_t ms, char* out, const size_t size) {
  out[0] = '\0';
  if (ms <= 0) return;
  const time_t seconds = static_cast<time_t>(ms / 1000);
  tm local{};
  localtime_r(&seconds, &local);
  const uint32_t date =
      static_cast<uint32_t>((local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday);
  pim::ui::formatDate(out, size, date, pim::ui::DateStyle::DayMonth, PIM_SERVICE.settings().appearance.dateOrder,
                      pim::ui::kEnglishDateNames);
}

}  // namespace

TrashScreen::TrashScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimListScreen("PimTrash", renderer, mappedInput, pim::ui::AppSlot::Home) {}

const char* TrashScreen::title() const { return tr(STR_PIM_TRASH); }

const char* TrashScreen::emptyText() const {
  return emptying ? tr(STR_PIM_EMPTYING_TRASH) : tr(STR_PIM_TRASH_IS_EMPTY);
}

void TrashScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  loadTrash();
}

void TrashScreen::loadTrash() {
  pim::PVector<TrashRow> loaded;
  if (PIM_SERVICE.isOpen()) {
    const pim::PimStore& store = PIM_SERVICE.store();
    const pim::PVector<pim::RecordId> ids = pim::ui::trashNewestFirst(store);
    loaded.reserve(ids.size());
    for (const pim::RecordId& id : ids) {
      const pim::ItemSummary* summary = store.summary(id);
      if (!summary) continue;
      TrashRow row;
      row.id = id;
      row.title = summary->title;
      formatDeleted(summary->trashedAt, row.deleted, sizeof(row.deleted));
      loaded.push_back(std::move(row));
    }
  }
  {
    RenderLock lock;
    rows.swap(loaded);  // the old rows are freed after the lock
    selectedRow = -1;
    rowsChanged(true);
  }
  requestUpdate();
}

void TrashScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  const TrashRow& row = rows[index];
  item.label = row.title.empty() ? tr(STR_PIM_UNTITLED) : row.title.c_str();
  item.value = row.deleted;
  if (static_cast<int32_t>(index) == selectedRow) item.state = fui::StateSelected;
}

void TrashScreen::onRow(const uint32_t index) {
  {
    RenderLock lock;
    selectedRow = static_cast<int32_t>(index) == selectedRow ? -1 : static_cast<int32_t>(index);
  }
  app.clearTapFlash();  // the selection shows instead
  requestUpdate();
}

const char* TrashScreen::actionLabel(const uint8_t index) const {
  switch (index) {
    case kRestore:
      return tr(STR_PIM_RESTORE);
    case kDeleteNow:  // short labels: Back takes a quarter of the bar
      return tr(STR_DELETE);
    default:
      return tr(STR_PIM_EMPTY_TRASH_SHORT);
  }
}

bool TrashScreen::actionEnabled(const uint8_t index) const {
  if (index == kEmpty) return !rows.empty();
  return selectedRow >= 0 && selectedRow < static_cast<int32_t>(rows.size());
}

void TrashScreen::onAction(const uint8_t index) {
  if (!actionEnabled(index) || !PIM_SERVICE.isOpen()) return;
  pim::PimStore& store = PIM_SERVICE.store();
  char text[160];
  if (index == kEmpty) {
    confirmAction(tr(STR_PIM_EMPTY_TRASH), tr(STR_PIM_EMPTY_TRASH_BODY), tr(STR_DELETE), [this] {
      {
        RenderLock lock;  // show "Emptying Trash..." while the card is written: many items take seconds
        emptying = true;
        rows.clear();
        selectedRow = -1;
        rowsChanged();
      }
      requestUpdate();
      LOG_INF("PIM", "Trash emptied: %u", static_cast<unsigned>(PIM_SERVICE.store().emptyTrash()));
      {
        RenderLock lock;
        emptying = false;
      }
      loadTrash();
    });
    return;
  }
  const TrashRow& row = rows[selectedRow];
  const pim::RecordId id = row.id;
  if (index == kRestore) {
    app.clearTapFlash();
    if (!store.restoreItem(id)) LOG_ERR("PIM", "Not restored");
    loadTrash();
    return;
  }
  char title[48];
  pim::ui::shortTitle(row.title.empty() ? tr(STR_PIM_UNTITLED) : row.title.c_str(), title, sizeof(title), 40);
  snprintf(text, sizeof(text), tr(STR_PIM_DELETE_NOW_FORMAT), title);
  confirmAction(tr(STR_PIM_DELETE_NOW), text, tr(STR_DELETE), [this, id] {
    if (!PIM_SERVICE.store().deleteItem(id)) LOG_ERR("PIM", "Not deleted");
    loadTrash();
  });
}

#endif  // CROSSPDA_PIM
