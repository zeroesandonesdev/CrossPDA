#if CROSSPDA_PIM

#include "ContactsListScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimFrameLayout.h>
#include <PimCategories.h>

#include <algorithm>

#include "PimNavigation.h"
#include "PimService.h"

namespace fui = freeink::ui;

namespace {

enum ListAction : uint8_t { kNew, kSearch };
constexpr int16_t kStripWidth = pim::ui::kMinTouchSize;  // cells are content/13 high: 48 px or more portrait

uint32_t letterBit(const char letter) { return 1u << (letter == '#' ? 26 : letter - 'A'); }

}  // namespace

ContactsListScreen::ContactsListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimListScreen("PimContacts", renderer, mappedInput, pim::ui::AppSlot::Contacts) {}

const char* ContactsListScreen::title() const { return tr(STR_PIM_CONTACTS); }

const char* ContactsListScreen::emptyText() const { return tr(STR_PIM_NO_CONTACTS); }

void ContactsListScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  app.on(kLetterAction, &ContactsListScreen::onLetter, this);
  // Back from a contact returns to the group and letter it was opened from.
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  if (!history.empty()) {
    const int64_t kept = history.top().anchor.time;
    const auto keptGroup = static_cast<uint8_t>(kept & 0xFF);
    const auto keptLetter = static_cast<char>((kept >> 8) & 0xFF);
    RenderLock lock;
    group = keptGroup >= 1 && keptGroup <= pim::ui::kLetterGroups ? static_cast<uint8_t>(keptGroup - 1)
                                                                   : pim::ui::kAllGroups;
    onlyLetter = group != pim::ui::kAllGroups && pim::ui::contactListed(keptLetter, group, '\0') ? keptLetter : '\0';
  }
  loadContacts(pim::RecordId{}, true);
}

// Low byte: the group + 1 (0, a new entry's, for all); next byte: the letter, or 0.
int64_t ContactsListScreen::anchorTime() const {
  const int64_t kept = group == pim::ui::kAllGroups ? 0 : group + 1;
  return kept | (static_cast<int64_t>(static_cast<uint8_t>(onlyLetter)) << 8);
}

void ContactsListScreen::saveIndexChoice() {
  if (PIM_SERVICE.history().empty()) return;
  pim::ui::ScrollAnchor anchor;  // the list starts at its top
  anchor.time = anchorTime();
  PIM_SERVICE.history().setAnchor(anchor);
}

void ContactsListScreen::onNotebookChanged() {
  {
    RenderLock lock;
    listTop = 0;
  }
  loadContacts(pim::RecordId{}, false);
}

bool ContactsListScreen::onBack() {
  if (group == pim::ui::kAllGroups) return false;
  {
    RenderLock lock;
    if (onlyLetter != '\0') {
      onlyLetter = '\0';
    } else {
      group = pim::ui::kAllGroups;
    }
    listTop = 0;
  }
  app.clearTapFlash();
  saveIndexChoice();
  loadContacts(pim::RecordId{}, false);
  return true;
}

void ContactsListScreen::loadContacts(const pim::RecordId& select, const bool restorePage) {
  pim::PVector<ContactRow> loaded;
  uint16_t groups = 0;
  uint32_t present = 0;
  int32_t selected = -1;
  if (PIM_SERVICE.isOpen()) {
    PIM_SERVICE.dropMissingCategory(pim::ui::AppSlot::Contacts);  // the category went: All
    const pim::PimStore& store = PIM_SERVICE.store();
    const pim::ui::CategoryFilter& category = PIM_SERVICE.categoryFilter(pim::ui::AppSlot::Contacts);
    const pim::PVector<pim::RecordId> ids = pim::ui::sortedContacts(store, pim::RecordId{});
    loaded.reserve(ids.size());
    for (const pim::RecordId& id : ids) {
      if (!pim::ui::matchesCategory(store, id, category)) continue;
      const pim::ItemSummary* summary = store.summary(id);
      const char letter = pim::ui::contactLetter(*summary);
      groups |= static_cast<uint16_t>(1u << pim::ui::contactGroupOf(letter));
      present |= letterBit(letter);
      if (!pim::ui::contactListed(letter, group, onlyLetter)) continue;
      ContactRow row;
      row.id = id;
      pim::ui::contactListName(*summary, row.name);
      if (id == select) selected = static_cast<int32_t>(loaded.size());
      loaded.push_back(std::move(row));
    }
  }
  {
    RenderLock lock;
    rows.swap(loaded);  // the old rows are freed after the lock, below
    groupsPresent = groups;
    lettersPresent = present;
    if (selected >= 0) listTop = pim::ui::listPageTop(static_cast<uint32_t>(selected), rowsPerPage());
    rowsChanged(restorePage);
  }
  beforePage(listTop);
  requestUpdate();
}

void ContactsListScreen::beforePage(const uint32_t top) {
  // Only the page shown: the company is on the card, not in the summary.
  const uint32_t end = std::min<uint32_t>(static_cast<uint32_t>(rows.size()), top + rowsPerPage());
  pim::PVector<pim::PString> companies;
  companies.reserve(end > top ? end - top : 0);
  pim::Item card;  // reused: an Item is large
  for (uint32_t i = top; i < end; ++i) {
    if (PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(rows[i].id, card)) {
      companies.push_back(card.company);
    } else {
      companies.emplace_back();
    }
  }
  RenderLock lock;
  for (uint32_t i = top; i < end; ++i) rows[i].company.swap(companies[i - top]);
}

void ContactsListScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  const ContactRow& row = rows[index];
  item.label = row.name.empty() ? tr(STR_PIM_UNTITLED) : row.name.c_str();
  if (!row.company.empty() && row.company != row.name) item.value = row.company.c_str();
}

void ContactsListScreen::onRow(const uint32_t index) {
  app.clearTapFlash();
  PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenContactView, pim::ui::AppSlot::Contacts,
                          rows[index].id);
}

void ContactsListScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const auto listWidth = static_cast<int16_t>(content.width - kStripWidth);
  screen.insetContent(fui::Insets{0, kStripWidth, 0, 0});  // the SDK list fills the layout area
  PimListScreen::buildContent(screen, fui::Rect{content.x, content.y, listWidth, content.height});
  if (groupsPresent == 0) return;
  // The index: every group, or the chosen group's letters; each cell one tap area.
  auto& target = screen.target();
  fui::TextStyle style = screen.theme().smallText;
  style.align = fui::TextAlign::Center;
  style.bold = true;
  const int16_t lineHeight = target.lineHeight(style.font);
  const auto x = static_cast<int16_t>(content.x + listWidth);
  target.line(fui::Point{x, content.y}, fui::Point{x, static_cast<int16_t>(content.y + content.height - 1)}, 1,
              fui::Paint::solid(fui::Color::Black));
  char letters[3];
  const uint8_t cells = group == pim::ui::kAllGroups ? pim::ui::kLetterGroups : pim::ui::contactGroupLetters(group, letters);
  for (uint8_t cellIndex = 0; cellIndex < cells; ++cellIndex) {
    const auto top = static_cast<int16_t>(content.y + content.height * cellIndex / pim::ui::kLetterGroups);
    const auto bottom = static_cast<int16_t>(content.y + content.height * (cellIndex + 1) / pim::ui::kLetterGroups);
    const fui::Rect cell{static_cast<int16_t>(x + 1), top, static_cast<int16_t>(kStripWidth - 1),
                         static_cast<int16_t>(bottom - top)};
    char label[4];
    bool has = false;
    bool chosen = false;
    if (group == pim::ui::kAllGroups) {
      pim::ui::contactGroupLabel(cellIndex, label);
      has = (groupsPresent & (1u << cellIndex)) != 0;
    } else {
      label[0] = letters[cellIndex];
      label[1] = '\0';
      has = (lettersPresent & letterBit(letters[cellIndex])) != 0;
      chosen = onlyLetter == letters[cellIndex];
    }
    fui::TextStyle cellStyle = style;
    if (chosen) {
      target.fill(cell, fui::Paint::solid(fui::Color::Black));
      cellStyle.inverted = true;
    }
    target.text(
        fui::Rect{cell.x, static_cast<int16_t>(cell.y + (cell.height - lineHeight) / 2), cell.width, lineHeight}, label,
        cellStyle);
    if (has) {
      screen.frame().hit(cell, kLetterAction, cellIndex, fui::InputTouch);
    } else {
      greyOut(cell);  // no contact there
    }
  }
}

void ContactsListScreen::chooseIndex(const int16_t cell) {
  {
    RenderLock lock;
    if (group == pim::ui::kAllGroups) {
      if (cell < 0 || cell >= pim::ui::kLetterGroups) return;
      group = static_cast<uint8_t>(cell);
    } else {
      char letters[3];
      const uint8_t count = pim::ui::contactGroupLetters(group, letters);
      if (cell < 0 || cell >= count) return;
      // The chosen letter again goes back to the whole group.
      onlyLetter = onlyLetter == letters[cell] ? '\0' : letters[cell];
    }
    listTop = 0;
  }
  saveIndexChoice();
  loadContacts(pim::RecordId{}, false);
}

// Spec "Choosing a group".
void ContactsListScreen::onLetter(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ContactsListScreen*>(user);
  if (!self->rowsReady()) return;
  self->app.clearTapFlash();
  self->chooseIndex(event.value);
}

const char* ContactsListScreen::actionLabel(const uint8_t index) const {
  return index == kNew ? tr(STR_PIM_NEW) : tr(STR_SEARCH);
}

void ContactsListScreen::onAction(const uint8_t index) {
  app.clearTapFlash();
  if (index == kSearch) {
    startSearch(searchRoleOf(appSlot()));
    return;
  }
  if (index != kNew || !PIM_SERVICE.isOpen()) return;
  // Spec pim-navigation: new items other than notes go to the default notebook.
  newContact(PIM_SERVICE.store().defaultNotebook(), [this](const pim::RecordId& id) { loadContacts(id, false); });
}

#endif  // CROSSPDA_PIM
