#if CROSSPDA_PIM

#include "CategoryScreen.h"

#include <I18n.h>
#include <PimCategories.h>
#include <PimFrameLayout.h>

#include <algorithm>
#include <cstdio>

#include "PimService.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;

}  // namespace

CategoryScreen::CategoryScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::AppSlot app,
                               std::shared_ptr<pim::RecordId> choice)
    : PimScreen("PimCategory", renderer, mappedInput, app), choice(std::move(choice)) {}

const char* CategoryScreen::title() const { return tr(STR_PIM_CATEGORY); }

void CategoryScreen::onEnterScreen() {
  app.on(kRowAction, &CategoryScreen::onRowEvent, this);
  app.on(kSearchAction, &CategoryScreen::onSearchEvent, this);
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  // Under the search row.
  rowsPerPage =
      static_cast<uint8_t>(std::clamp<int>((frame.content.height - kRowHeight) / kRowHeight, 1, kMaxRowsPerPage));
  load();
}

void CategoryScreen::load() {
  pim::PVector<pim::RecordId> found;
  pim::PVector<pim::PString> labels;
  if (PIM_SERVICE.isOpen()) {
    const pim::PimStore& store = PIM_SERVICE.store();
    found = pim::ui::categoriesMatching(store, query);
    labels.reserve(found.size());
    for (const pim::RecordId& id : found) labels.push_back(store.tag(id)->name);
  }
  const size_t pages = std::max<size_t>(1, (found.size() + rowsPerPage - 1) / rowsPerPage);
  {
    RenderLock lock;
    ids.swap(found);
    names.swap(labels);
    page = 0;
    pageCount = static_cast<uint16_t>(std::min<size_t>(pages, UINT16_MAX));
    rowsDrawn = false;
  }
  app.clearTapFlash();  // the pressed index would mark a row of the new list
  requestUpdate();
}

void CategoryScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  rowsDrawn = true;
  const fui::ThemeTokens& theme = screen.theme();
  char searchText[96];
  if (query.empty()) {
    snprintf(searchText, sizeof(searchText), "%s", tr(STR_PIM_SEARCH_DOTS));
  } else {
    snprintf(searchText, sizeof(searchText), tr(STR_PIM_SEARCH_FORMAT), query.c_str());
  }
  fui::ButtonProps search;
  search.label = searchText;
  search.action = kSearchAction;
  search.minTouchSize = pim::ui::kMinTouchSize;
  search.text.font = theme.fontBody;
  search.text.align = fui::TextAlign::Left;
  screen.button(search, screen.takeTop(kRowHeight));

  if (ids.empty()) {
    fui::TextStyle style = theme.bodyText;
    style.align = fui::TextAlign::Center;
    const fui::Rect rest = screen.takeTop(content.height);  // what is left
    screen.target().text(rest, query.empty() ? tr(STR_PIM_NO_CATEGORIES) : tr(STR_PIM_NOTHING_FOUND), style);
    return;
  }
  const size_t first = static_cast<size_t>(page) * rowsPerPage;
  const size_t end = std::min(ids.size(), first + rowsPerPage);
  fui::ListItem items[kMaxRowsPerPage];
  for (size_t i = first; i < end; ++i) {
    fui::ListItem& item = items[i - first];
    item.actionValue = static_cast<int16_t>(i);  // the whole list's index, safe across page turns
    item.label = names[i].c_str();
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(end - first);
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = theme.bodyText;
  props.rowHeight = kRowHeight;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.list(props);
}

void CategoryScreen::typeQuery() {
  askSearchText(query, [this](const pim::PString& typed) {
    {
      RenderLock lock;
      query = typed;
    }
    load();
  });
}

const char* CategoryScreen::actionLabel(const uint8_t index) const {
  return index == 0 ? tr(STR_PIM_PREVIOUS) : tr(STR_PIM_NEXT);
}

void CategoryScreen::onAction(const uint8_t index) { turnPage(index == 0 ? -1 : 1); }

bool CategoryScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action == pim::ui::ButtonAction::Previous || action == pim::ui::ButtonAction::Next) {
    turnPage(action == pim::ui::ButtonAction::Next ? 1 : -1);
    return true;
  }
  return false;
}

// Back first clears a search, then closes without a choice.
bool CategoryScreen::onBack() {
  if (!query.empty()) {
    {
      RenderLock lock;
      query.clear();
    }
    load();
    return true;
  }
  app.clearTapFlash();
  finish();
  return true;
}

void CategoryScreen::turnPage(const int delta) {
  const int next = page + delta;
  if (next < 0 || next >= pageCount) return;
  {
    RenderLock lock;
    page = static_cast<uint16_t>(next);
  }
  app.clearTapFlash();
  requestUpdate();
}

void CategoryScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<CategoryScreen*>(user);
  if (!self->rowsDrawn || event.value < 0) return;
  const auto index = static_cast<size_t>(event.value);
  if (index >= self->ids.size()) return;
  if (self->choice) *self->choice = self->ids[index];
  self->app.clearTapFlash();
  self->finish();
}

void CategoryScreen::onSearchEvent(const fui::ActionEvent& /*event*/, void* user) {
  static_cast<CategoryScreen*>(user)->typeQuery();
}

#endif  // CROSSPDA_PIM
