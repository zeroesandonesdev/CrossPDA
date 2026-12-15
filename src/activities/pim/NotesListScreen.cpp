#if CROSSPDA_PIM

#include "NotesListScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimCategories.h>
#include <PimNotebookPicker.h>

#include "PimListIcons.h"
#include "PimNavigation.h"
#include "PimService.h"

namespace fui = freeink::ui;

namespace {

enum ListAction : uint8_t { kNew, kSearch, kShow };
enum ArrangeAction : uint8_t { kUp, kDown, kToTop };

const fui::BitmapRef kLinkMark = fui::bitmapFromIcon(icon_pim_link_20);

}  // namespace

NotesListScreen::NotesListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimListScreen("PimNotes", renderer, mappedInput, pim::ui::AppSlot::Notes) {}

const char* NotesListScreen::title() const { return tr(STR_PIM_NOTES); }

const char* NotesListScreen::emptyText() const { return tr(STR_PIM_NO_NOTES); }

void NotesListScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  loadNotes(pim::RecordId{}, true);
}

void NotesListScreen::onNotebookChanged() {
  {
    RenderLock lock;
    listTop = 0;
    selectedRow = -1;
  }
  loadNotes(pim::RecordId{}, false);
}

// Back ends moving notes before it leaves the list.
bool NotesListScreen::onBack() {
  if (!arranging) return false;
  setArranging(false);
  return true;
}

bool NotesListScreen::backEnabled() const { return arranging || PimScreen::backEnabled(); }

void NotesListScreen::loadNotes(const pim::RecordId& select, const bool restorePage) {
  pim::PVector<NoteRow> loaded;
  if (PIM_SERVICE.isOpen()) {
    pim::PimStore& store = PIM_SERVICE.store();
    const pim::PVector<pim::ui::OrderedNote> notes =
        pim::ui::notesUnder(store, PIM_SERVICE.currentNotebook(pim::ui::AppSlot::Notes));
    PIM_SERVICE.dropMissingCategory(pim::ui::AppSlot::Notes);  // the category went: All
    const pim::ui::CategoryFilter& category = PIM_SERVICE.categoryFilter(pim::ui::AppSlot::Notes);
    loaded.reserve(notes.size());
    for (const pim::ui::OrderedNote& note : notes) {
      const pim::ItemSummary* summary = store.summary(note.id);
      if (!summary || !pim::ui::matchesCategory(store, note.id, category)) continue;
      NoteRow row;
      row.id = note.id;
      row.notebook = note.notebook;
      row.title = summary->title;
      for (const pim::PimStore::LinkView& link : store.linksOf(note.id)) {
        if (link.type == pim::LinkType::Attached) row.linked = true;  // not tags or subtasks
      }
      loaded.push_back(std::move(row));
    }
  }
  int32_t selected = -1;
  for (size_t i = 0; i < loaded.size() && select != pim::RecordId{}; ++i) {
    if (loaded[i].id == select) selected = static_cast<int32_t>(i);
  }
  {
    RenderLock lock;
    rows.swap(loaded);  // the old rows are freed after the lock, below
    selectedRow = selected;
    if (selected >= 0) listTop = pim::ui::listPageTop(static_cast<uint32_t>(selected), rowsPerPage());
    rowsChanged(restorePage);
  }
  requestUpdate();
}

void NotesListScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  const NoteRow& row = rows[index];
  item.label = row.title.empty() ? tr(STR_PIM_UNTITLED) : row.title.c_str();
  if (row.linked) item.valueIcon = &kLinkMark;
  if (arranging && static_cast<int32_t>(index) == selectedRow) item.state = fui::StateSelected;
}

void NotesListScreen::onRow(const uint32_t index) {
  if (arranging) {
    {
      RenderLock lock;
      selectedRow = static_cast<int32_t>(index);
    }
    app.clearTapFlash();  // the selection shows instead
    requestUpdate();
    return;
  }
  app.clearTapFlash();
  PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenNoteView, pim::ui::AppSlot::Notes,
                          rows[index].id);
}

const char* NotesListScreen::actionLabel(const uint8_t index) const {
  if (arranging) {
    switch (index) {
      case kUp:
        return tr(STR_PIM_MOVE_UP);
      case kDown:
        return tr(STR_PIM_MOVE_DOWN);
      default:
        return tr(STR_PIM_TO_TOP);
    }
  }
  switch (index) {
    case kNew:
      return tr(STR_PIM_NEW);
    case kSearch:
      return tr(STR_SEARCH);
    default:
      return tr(STR_PIM_SHOW);
  }
}

bool NotesListScreen::actionEnabled(const uint8_t index) const {
  if (arranging) return selectedRow >= 0;
  return true;
}

void NotesListScreen::onAction(const uint8_t index) {
  app.clearTapFlash();
  if (!arranging) {
    if (index == kNew && PIM_SERVICE.isOpen()) {
      const pim::RecordId into =
          pim::ui::newItemNotebook(PIM_SERVICE.currentNotebook(pim::ui::AppSlot::Notes), PIM_SERVICE.store());
      newNote(into);
      return;
    }
    if (index == kSearch) {
      startSearch(searchRoleOf(appSlot()));
      return;
    }
    if (index != kShow) return;
    const char* options[] = {tr(STR_PIM_MOVE_NOTES)};
    showOptions(tr(STR_PIM_SHOW), options, 1, 0, [this](const int choice) {
      if (choice == 0) setArranging(true);
    });
    return;
  }
  switch (index) {
    case kUp:
      move(pim::ui::NoteMove::Up);
      return;
    case kDown:
      move(pim::ui::NoteMove::Down);
      return;
    default:
      move(pim::ui::NoteMove::ToTop);
      return;
  }
}

void NotesListScreen::setArranging(const bool on) {
  {
    RenderLock lock;
    arranging = on;
    selectedRow = -1;
  }
  requestUpdate();
}

void NotesListScreen::move(const pim::ui::NoteMove how) {
  if (selectedRow < 0 || selectedRow >= static_cast<int32_t>(rows.size())) return;
  pim::PVector<pim::ui::OrderedNote> order;
  order.reserve(rows.size());
  for (const NoteRow& row : rows) order.push_back({row.id, row.notebook});
  pim::RecordId before{};
  if (!pim::ui::noteMoveTarget(order, static_cast<size_t>(selectedRow), how, before)) return;
  const pim::RecordId moved = rows[selectedRow].id;
  if (!PIM_SERVICE.store().moveNoteBefore(moved, before)) {
    LOG_ERR("PIM", "Note not moved");
    return;
  }
  loadNotes(moved, false);
}

#endif  // CROSSPDA_PIM
