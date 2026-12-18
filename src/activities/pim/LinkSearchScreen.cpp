#if CROSSPDA_PIM

#include "LinkSearchScreen.h"

#include <I18n.h>
#include <PimFrameLayout.h>
#include <PimLinks.h>

#include <algorithm>
#include <cstdio>
#include <iterator>

#include "PimService.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;
constexpr uint8_t kTabRoles[] = {pim::kRoleNote, pim::kRoleTask, pim::kRoleEvent, pim::kRoleContact};

const char* tabLabel(const uint8_t role) {
  switch (role) {
    case pim::kRoleNote:
      return tr(STR_PIM_NOTES);
    case pim::kRoleTask:
      return tr(STR_PIM_TASKS);
    case pim::kRoleEvent:
      return tr(STR_PIM_EVENTS);
    default:
      return tr(STR_PIM_CONTACTS);
  }
}

}  // namespace

LinkSearchScreen::LinkSearchScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::AppSlot app,
                                   const char* heading, const pim::RecordId& record, const uint8_t roles,
                                   std::shared_ptr<pim::RecordId> choice, const bool leaveOutLinked,
                                   const uint8_t startRole)
    : PimScreen("PimLinkSearch", renderer, mappedInput, app),
      record(record),
      roles(roles),
      leaveOutLinked(leaveOutLinked),
      choice(std::move(choice)) {
  snprintf(this->heading, sizeof(this->heading), "%s", heading);
  for (size_t i = 0; roles == 0 && i < std::size(kTabRoles); ++i) {
    if (startRole & kTabRoles[i]) {
      tab = static_cast<uint8_t>(i);
      break;
    }
  }
}

uint8_t LinkSearchScreen::tabRole() const { return roles != 0 ? roles : kTabRoles[tab]; }

void LinkSearchScreen::onEnterScreen() {
  app.on(kRowAction, &LinkSearchScreen::onRowEvent, this);
  app.on(kSearchAction, &LinkSearchScreen::onSearchEvent, this);
  app.on(kTabAction, &LinkSearchScreen::onTabEvent, this);
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  // Under the search row, and the tab row when there are tabs.
  const int fixed = kRowHeight * (roles == 0 ? 2 : 1);
  rowsPerPage = static_cast<uint8_t>(std::clamp<int>((frame.content.height - fixed) / kRowHeight, 1, kMaxRowsPerPage));
  load();
}

void LinkSearchScreen::load() {
  pim::PVector<pim::RecordId> found;
  pim::PVector<pim::PString> names;
  if (PIM_SERVICE.isOpen()) {
    pim::PimStore& store = PIM_SERVICE.store();
    const uint8_t role = tabRole();
    found = query.empty() ? pim::ui::linkableItems(store, record, role, kMaxItems, leaveOutLinked)
                          : pim::ui::linkableMatches(store, record, query, role, kMaxItems, leaveOutLinked);
    names.reserve(found.size());
    for (const pim::RecordId& id : found) names.push_back(store.summary(id)->title);
  }
  const size_t pages = std::max<size_t>(1, (found.size() + rowsPerPage - 1) / rowsPerPage);
  {
    RenderLock lock;
    ids.swap(found);
    titles.swap(names);
    page = 0;
    pageCount = static_cast<uint16_t>(std::min<size_t>(pages, UINT16_MAX));
    rowsDrawn = false;
  }
  app.clearTapFlash();  // the pressed index would mark a row of the new list
  requestUpdate();
}

void LinkSearchScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  rowsDrawn = true;
  const fui::ThemeTokens& theme = screen.theme();
  fui::StyleSet tabStyles;
  tabStyles.explicitlySet = true;
  tabStyles.selected.background = fui::Paint::solid(fui::Color::Black);
  tabStyles.selected.foreground = fui::Paint::solid(fui::Color::White);
  tabStyles.active = tabStyles.selected;

  // The search row: what was typed, or an invitation to type.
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

  if (roles == 0) {
    const fui::Rect row = screen.takeTop(kRowHeight);
    const auto count = static_cast<int>(std::size(kTabRoles));
    for (int i = 0; i < count; ++i) {
      fui::ButtonProps button;
      button.label = tabLabel(kTabRoles[i]);
      button.action = kTabAction;
      button.value = static_cast<int16_t>(i);
      button.state = i == tab ? fui::StateSelected : fui::StateNormal;
      button.styles = tabStyles;
      button.minTouchSize = pim::ui::kMinTouchSize;
      button.text.font = theme.fontBody;
      button.text.align = fui::TextAlign::Center;
      const auto x = static_cast<int16_t>(row.x + row.width * i / count);
      const auto right = static_cast<int16_t>(row.x + row.width * (i + 1) / count);
      screen.button(button, fui::Rect{x, row.y, static_cast<int16_t>(right - x), row.height});
    }
  }

  if (ids.empty()) {
    fui::TextStyle style = theme.bodyText;
    style.align = fui::TextAlign::Center;
    const fui::Rect rest = screen.takeTop(content.height);  // what is left
    screen.target().text(rest, query.empty() ? tr(STR_PIM_NOTHING_TO_LINK) : tr(STR_PIM_NOTHING_FOUND), style);
    return;
  }
  const size_t first = static_cast<size_t>(page) * rowsPerPage;
  const size_t end = std::min(ids.size(), first + rowsPerPage);
  fui::ListItem items[kMaxRowsPerPage];
  for (size_t i = first; i < end; ++i) {
    fui::ListItem& item = items[i - first];
    item.actionValue = static_cast<int16_t>(i);  // the whole list's index, safe across page turns
    item.label = titles[i].empty() ? tr(STR_PIM_UNTITLED) : titles[i].c_str();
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

void LinkSearchScreen::typeQuery() {
  askSearchText(query, [this](const pim::PString& typed) {
    {
      RenderLock lock;
      query = typed;
    }
    load();
  });
}

const char* LinkSearchScreen::actionLabel(const uint8_t index) const {
  return index == 0 ? tr(STR_PIM_PREVIOUS) : tr(STR_PIM_NEXT);
}

void LinkSearchScreen::onAction(const uint8_t index) { turnPage(index == 0 ? -1 : 1); }

bool LinkSearchScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action == pim::ui::ButtonAction::Previous || action == pim::ui::ButtonAction::Next) {
    turnPage(action == pim::ui::ButtonAction::Next ? 1 : -1);
    return true;
  }
  return false;
}

// Back first clears a search, then closes without linking.
bool LinkSearchScreen::onBack() {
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

void LinkSearchScreen::turnPage(const int delta) {
  const int next = page + delta;
  if (next < 0 || next >= pageCount) return;
  {
    RenderLock lock;
    page = static_cast<uint16_t>(next);
  }
  app.clearTapFlash();
  requestUpdate();
}

void LinkSearchScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<LinkSearchScreen*>(user);
  if (!self->rowsDrawn || event.value < 0) return;
  const auto index = static_cast<size_t>(event.value);
  if (index >= self->ids.size()) return;
  if (self->choice) *self->choice = self->ids[index];
  self->app.clearTapFlash();
  self->finish();
}

void LinkSearchScreen::onSearchEvent(const fui::ActionEvent& /*event*/, void* user) {
  static_cast<LinkSearchScreen*>(user)->typeQuery();
}

void LinkSearchScreen::onTabEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<LinkSearchScreen*>(user);
  if (self->roles != 0 || event.value < 0 || static_cast<size_t>(event.value) >= std::size(kTabRoles)) return;
  if (event.value == self->tab) return;
  {
    RenderLock lock;
    self->tab = static_cast<uint8_t>(event.value);
  }
  self->load();
}

#endif  // CROSSPDA_PIM
