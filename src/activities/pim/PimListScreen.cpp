#if CROSSPDA_PIM

#include "PimListScreen.h"

#include <PimFrameLayout.h>

#include <algorithm>

#include "PimListIcons.h"
#include "PimService.h"

namespace fui = freeink::ui;

const fui::BitmapRef kPimLinkMark = fui::bitmapFromIcon(icon_pim_link_20);

void drawPimList(UiAppHost::UiScreen& screen, const PimListRows& rows, const fui::ActionId action, const bool longPress,
                 const int16_t height) {
  fui::ListProps props;
  props.items = rows.items;
  props.count = rows.count;
  props.rowProvider = rows.provider;
  props.rowProviderCtx = rows.context;
  props.action = action;
  props.inputMask = static_cast<uint16_t>(longPress ? fui::InputTouch | fui::InputLongPress : fui::InputTouch);
  props.labelText = screen.theme().bodyText;
  props.rowHeight = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.list(props, height);
}

uint8_t PimListScreen::rowsPerPage() const {
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  const uint8_t rows = pim::ui::listRowsPerPage(PIM_SERVICE.settings().appearance.density,
                                                static_cast<int16_t>(frame.content.height - reservedBottom()));
  return std::min(rows, kMaxRows);
}

void PimListScreen::onEnterScreen() { app.on(kRowAction, &PimListScreen::onRowEvent, this); }

void PimListScreen::rowsChanged(const bool restorePage) {
  const uint32_t count = listCount();
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  const pim::RecordId anchor = history.empty() ? pim::RecordId{} : history.top().anchor.item;
  if (restorePage && anchor != pim::RecordId{}) {
    for (uint32_t i = 0; i < count; ++i) {
      if (rowId(i) == anchor) {
        // The anchor is the page's first row (a letter jump's too).
        listTop = alignedPages() ? pim::ui::listPageTop(i, rowsPerPage()) : i;
        break;
      }
    }
  }
  if (listTop >= count) listTop = count == 0 ? 0 : pim::ui::listPageTop(count - 1, rowsPerPage());
  rowsDrawn = false;
}

void PimListScreen::showRow(const uint32_t index, const bool atTop) {
  const uint32_t top = atTop ? index : pim::ui::listPageTop(index, rowsPerPage());
  beforePage(top);
  {
    RenderLock lock;
    listTop = top;
    rowsDrawn = false;
  }
  pim::ui::ScrollAnchor anchor;
  if (listTop < listCount()) anchor.item = pageAnchor(listTop);
  anchor.time = anchorTime();
  if (!PIM_SERVICE.history().empty()) PIM_SERVICE.history().setAnchor(anchor);
  app.clearTapFlash();
  requestUpdate();
}

bool PimListScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action != pim::ui::ButtonAction::Previous && action != pim::ui::ButtonAction::Next) return false;
  const uint32_t top =
      pim::ui::turnListPage(listTop, action == pim::ui::ButtonAction::Next ? 1 : -1, listCount(), rowsPerPage());
  if (top != listTop) showRow(top);
  return true;
}

void PimListScreen::buildContent(UiScreen& screen, const fui::Rect area) {
  const fui::Rect content{area.x, area.y, area.width, static_cast<int16_t>(area.height - reservedBottom())};
  const uint32_t count = listCount();
  if (count == 0) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    screen.target().text(content, emptyText(), style);
    return;
  }
  const uint8_t perPage = rowsPerPage();
  // A density change can leave the top mid-page: start the page there.
  const uint32_t top = std::min(listTop, count - 1);
  const uint32_t end = std::min<uint32_t>(count, top + perPage);
  fui::ListItem items[kMaxRows];
  for (uint32_t i = top; i < end; ++i) {
    fui::ListItem& item = items[i - top];
    item.actionValue = static_cast<int16_t>(i - top);  // relative: lists can pass int16_t
    fillRow(i, item);
  }
  PimListRows list;
  list.items = items;
  list.count = static_cast<uint16_t>(end - top);
  drawPimList(screen, list, kRowAction, usesLongPress(), reservedBottom() > 0 ? content.height : 0);
}

void PimListScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<PimListScreen*>(user);
  const uint32_t count = self->listCount();
  if (!self->rowsDrawn || event.value < 0 || count == 0) return;
  const uint32_t index = std::min(self->listTop, count - 1) + static_cast<uint32_t>(event.value);  // as drawn
  if (index >= count) return;
  if (event.longPress) {
    self->onRowLongPress(index);
  } else {
    self->onRow(index);
  }
}

#endif  // CROSSPDA_PIM
