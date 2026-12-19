#if CROSSPDA_PIM

#include "NotebookPickerScreen.h"

#include <I18n.h>
#include <PimFrameLayout.h>

#include <algorithm>
#include <cstdio>

#include "PimService.h"

namespace fui = freeink::ui;
using pim::ui::PickerRow;
using pim::ui::PickerRowKind;

namespace {

constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;
constexpr int16_t kHeadingGap = 14;
// One tap area per row; with the frame, strip and action bar this stays
// within UiAppHost's 24 tap areas.
constexpr uint8_t kMaxRowsPerPage = 12;

const char* headingLabel(const pim::ui::PickerHeading heading) {
  switch (heading) {
    case pim::ui::PickerHeading::Recent:
      return tr(STR_PIM_RECENT);
    case pim::ui::PickerHeading::Pinned:
      return tr(STR_PIM_PINNED);
    case pim::ui::PickerHeading::Notebooks:
      return tr(STR_PIM_NOTEBOOKS);
  }
  return "";
}

}  // namespace

NotebookPickerScreen::NotebookPickerScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                           const pim::ui::AppSlot app)
    : PimScreen("PimNotebookPicker", renderer, mappedInput, app) {}

NotebookPickerScreen::NotebookPickerScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                           const pim::ui::AppSlot app, std::shared_ptr<pim::RecordId> choice,
                                           const pim::RecordId& current, const bool offersNone, const char* noneLabel)
    : PimScreen("PimNotebookPicker", renderer, mappedInput, app),
      choice(std::move(choice)),
      current(current),
      offersNone(offersNone),
      noneLabel(noneLabel) {}

const char* NotebookPickerScreen::title() const { return tr(STR_PIM_NOTEBOOKS); }

void NotebookPickerScreen::onEnterScreen() {
  app.on(kRowAction, &NotebookPickerScreen::onRowEvent, this);
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  rowsPerPage = static_cast<uint8_t>(std::clamp<int>(frame.content.height / kRowHeight, 1, kMaxRowsPerPage));
  showLevel(pim::RecordId{});
}

void NotebookPickerScreen::showLevel(const pim::RecordId& newLevel) {
  pim::PVector<PickerRow> newRows;
  if (PIM_SERVICE.isOpen()) {
    const pim::ui::PimSettings& settings = PIM_SERVICE.settings();
    newRows = pim::ui::notebookPickerRows(PIM_SERVICE.store(), newLevel, settings.navigation.recentNotebooks,
                                          settings.home.pinnedNotebooks);
  } else {
    PickerRow all;
    all.kind = PickerRowKind::All;
    newRows.push_back(all);
  }
  const bool root = newRows.empty() || newRows[0].kind == PickerRowKind::All;
  if (choice && !offersNone) {
    // A record goes in one notebook, not All.
    newRows.erase(std::remove_if(newRows.begin(), newRows.end(),
                                 [](const PickerRow& row) { return row.kind == PickerRowKind::All; }),
                  newRows.end());
  }
  const size_t pages = std::max<size_t>(1, (newRows.size() + rowsPerPage - 1) / rowsPerPage);
  {
    RenderLock lock;
    rows = std::move(newRows);
    level = root ? pim::RecordId{} : newLevel;
    page = 0;
    pageCount = static_cast<uint16_t>(std::min<size_t>(pages, UINT16_MAX));
    actions = pageCount > 1 ? 2 : 0;
    rowsDrawn = false;
  }
  app.clearTapFlash();  // the pressed index would mark a row of the new level
  requestUpdate();
}

void NotebookPickerScreen::buildContent(UiScreen& screen, const fui::Rect /*content*/) {
  rowsDrawn = true;
  const pim::RecordId& shown = choice ? current : PIM_SERVICE.currentNotebook(appSlot());
  const size_t first = static_cast<size_t>(page) * rowsPerPage;
  const size_t end = std::min(rows.size(), first + rowsPerPage);
  fui::ListItem items[kMaxRowsPerPage];
  char upText[96];
  char allInText[96];
  for (size_t i = first; i < end; ++i) {
    const PickerRow& row = rows[i];
    fui::ListItem& item = items[i - first];
    item.actionValue = static_cast<int16_t>(i);
    item.label = row.name.c_str();
    switch (row.kind) {
      case PickerRowKind::Heading:
        item.isHeader = true;
        item.label = headingLabel(row.heading);
        break;
      case PickerRowKind::All:
        item.label = !offersNone ? tr(STR_PIM_ALL) : noneLabel ? noneLabel : tr(STR_NONE_OPT);
        break;
      case PickerRowKind::Up:
        std::snprintf(upText, sizeof(upText), "< %s", row.name.empty() ? tr(STR_PIM_NOTEBOOKS) : row.name.c_str());
        item.label = upText;
        break;
      case PickerRowKind::AllIn:
        std::snprintf(allInText, sizeof(allInText), tr(STR_PIM_ALL_IN_FORMAT), row.name.c_str());
        item.label = allInText;
        break;
      case PickerRowKind::Notebook:
        if (row.hasChildren) item.value = ">";
        break;
      case PickerRowKind::Shortcut:
        break;
    }
    // Highlight the notebook shown now, wherever a row picks it.
    const bool picksShown = row.kind == PickerRowKind::All
                                ? shown == pim::RecordId{}
                                : row.kind != PickerRowKind::Up && row.kind != PickerRowKind::Heading &&
                                      !(row.kind == PickerRowKind::Notebook && row.hasChildren) && row.id == shown;
    if (picksShown) item.state = fui::StateSelected;
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(end - first);
  props.action = kRowAction;
  props.inputMask = static_cast<uint16_t>(fui::InputTouch | fui::InputLongPress);
  props.labelText = screen.theme().bodyText;
  props.rowHeight = kRowHeight;
  props.rowGap = 0;
  // A heading takes one row's height, its label kHeadingGap down so it
  // clears the row above; pages still fit.
  props.headerRowHeight = static_cast<int16_t>(kRowHeight - kHeadingGap);
  props.sectionGap = kHeadingGap;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.list(props);
}

const char* NotebookPickerScreen::actionLabel(const uint8_t index) const {
  return index == 0 ? tr(STR_PIM_PREVIOUS) : tr(STR_PIM_NEXT);
}

void NotebookPickerScreen::onAction(const uint8_t index) {
  if (index < actions) turnPage(index == 0 ? -1 : 1);
}

bool NotebookPickerScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action == pim::ui::ButtonAction::Previous || action == pim::ui::ButtonAction::Next) {
    turnPage(action == pim::ui::ButtonAction::Next ? 1 : -1);
    return true;
  }
  return false;
}

void NotebookPickerScreen::turnPage(const int delta) {
  const int next = page + delta;
  if (next < 0 || next >= pageCount) return;
  {
    RenderLock lock;
    page = static_cast<uint16_t>(next);
  }
  requestUpdate();
}

// Back goes up a level, and closes the picker at the top.
bool NotebookPickerScreen::onBack() {
  if (level == pim::RecordId{}) {
    finish();
  } else {
    showLevel(rows.empty() ? pim::RecordId{} : rows[0].id);  // rows[0] is Up
  }
  return true;
}

void NotebookPickerScreen::pick(const pim::RecordId& notebook) {
  if (choice) {
    *choice = notebook;
  } else {
    PIM_SERVICE.pickNotebook(appSlot(), notebook);
  }
  app.clearTapFlash();
  finish();
}

void NotebookPickerScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<NotebookPickerScreen*>(user);
  if (!self->rowsDrawn || event.value < 0 || static_cast<size_t>(event.value) >= self->rows.size()) return;
  const PickerRow row = self->rows[event.value];  // a copy: showLevel() replaces the rows
  if (event.longPress) {
    if (row.kind != PickerRowKind::All && row.kind != PickerRowKind::Up && PIM_SERVICE.togglePinnedNotebook(row.id)) {
      self->showLevel(self->level);
    }
    return;
  }
  switch (row.kind) {
    case PickerRowKind::All:
      self->pick(pim::RecordId{});
      return;
    case PickerRowKind::Up:
      self->showLevel(row.id);
      return;
    case PickerRowKind::AllIn:
    case PickerRowKind::Shortcut:
      self->pick(row.id);
      return;
    case PickerRowKind::Notebook:
      if (row.hasChildren) {
        self->showLevel(row.id);
      } else {
        self->pick(row.id);
      }
      return;
    case PickerRowKind::Heading:
      return;
  }
}

#endif  // CROSSPDA_PIM
