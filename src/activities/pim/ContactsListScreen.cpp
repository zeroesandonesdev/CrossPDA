#if CROSSPDA_PIM

#include "ContactsListScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimFrameLayout.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>

#include <algorithm>
#include <string>

#include "PimNavigation.h"
#include "PimService.h"
#include "activities/util/KeyboardEntryActivity.h"

namespace fui = freeink::ui;

namespace {

enum ListAction : uint8_t { kNew, kSearch };
constexpr int16_t kStripWidth = pim::ui::kMinTouchSize;  // cells are content/13 high: ~46 px portrait
constexpr size_t kNameMax = 60;                          // bytes typed for a name

}  // namespace

ContactsListScreen::ContactsListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimListScreen("PimContacts", renderer, mappedInput, pim::ui::AppSlot::Contacts) {}

const char* ContactsListScreen::title() const { return tr(STR_PIM_CONTACTS); }

const char* ContactsListScreen::emptyText() const { return tr(STR_PIM_NO_CONTACTS); }

void ContactsListScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  app.on(kLetterAction, &ContactsListScreen::onLetter, this);
  loadContacts(pim::RecordId{}, true);
}

void ContactsListScreen::onNotebookChanged() {
  {
    RenderLock lock;
    listTop = 0;
  }
  loadContacts(pim::RecordId{}, false);
}

void ContactsListScreen::loadContacts(const pim::RecordId& select, const bool restorePage) {
  pim::PVector<ContactRow> loaded;
  pim::PVector<char> loadedLetters;
  int32_t selected = -1;
  if (PIM_SERVICE.isOpen()) {
    const pim::PimStore& store = PIM_SERVICE.store();
    const pim::PVector<pim::RecordId> ids =
        pim::ui::sortedContacts(store, PIM_SERVICE.currentNotebook(pim::ui::AppSlot::Contacts));
    loaded.reserve(ids.size());
    loadedLetters.reserve(ids.size());
    for (const pim::RecordId& id : ids) {
      const pim::ItemSummary* summary = store.summary(id);
      ContactRow row;
      row.id = id;
      pim::ui::contactListName(*summary, row.name);
      if (id == select) selected = static_cast<int32_t>(loaded.size());
      loadedLetters.push_back(pim::ui::contactLetter(*summary));
      loaded.push_back(std::move(row));
    }
  }
  {
    RenderLock lock;
    rows.swap(loaded);  // the old rows are freed after the lock, below
    letters.swap(loadedLetters);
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
  // The contact view arrives with task 5.2.
  LOG_DBG("PIM", "Contact %u has no view yet", static_cast<unsigned>(index));
}

void ContactsListScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const auto listWidth = static_cast<int16_t>(content.width - kStripWidth);
  screen.insetContent(fui::Insets{0, kStripWidth, 0, 0});  // the SDK list fills the layout area
  PimListScreen::buildContent(screen, fui::Rect{content.x, content.y, listWidth, content.height});
  if (rows.empty()) return;
  // The letter strip: A-B to Y-Z, each pair one tap area.
  auto& target = screen.target();
  fui::TextStyle style = screen.theme().smallText;
  style.align = fui::TextAlign::Center;
  style.bold = true;
  const int16_t lineHeight = target.lineHeight(style.font);
  const auto x = static_cast<int16_t>(content.x + listWidth);
  target.line(fui::Point{x, content.y}, fui::Point{x, static_cast<int16_t>(content.y + content.height - 1)}, 1,
              fui::Paint::solid(fui::Color::Black));
  for (uint8_t pair = 0; pair < pim::ui::kLetterPairs; ++pair) {
    const auto top = static_cast<int16_t>(content.y + content.height * pair / pim::ui::kLetterPairs);
    const auto bottom = static_cast<int16_t>(content.y + content.height * (pair + 1) / pim::ui::kLetterPairs);
    const fui::Rect cell{static_cast<int16_t>(x + 1), top, static_cast<int16_t>(kStripWidth - 1),
                         static_cast<int16_t>(bottom - top)};
    const char label[] = {static_cast<char>('A' + pair * 2), static_cast<char>('B' + pair * 2), '\0'};
    target.text(
        fui::Rect{cell.x, static_cast<int16_t>(cell.y + (cell.height - lineHeight) / 2), cell.width, lineHeight}, label,
        style);
    if (pim::ui::firstInPair(letters, pair) < letters.size()) {
      screen.frame().hit(cell, kLetterAction, pair, fui::InputTouch);
    } else {
      greyOut(cell);  // no contact in the pair
    }
  }
}

// Spec "Letter jump".
void ContactsListScreen::onLetter(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ContactsListScreen*>(user);
  if (!self->rowsReady() || event.value < 0 || event.value >= pim::ui::kLetterPairs) return;
  const size_t index = pim::ui::firstInPair(self->letters, static_cast<uint8_t>(event.value));
  if (index >= self->rows.size()) return;
  self->showRow(static_cast<uint32_t>(index), true);  // the letter at the top
}

const char* ContactsListScreen::actionLabel(const uint8_t index) const {
  return index == kNew ? tr(STR_PIM_NEW) : tr(STR_SEARCH);
}

bool ContactsListScreen::actionEnabled(const uint8_t index) const {
  return index != kSearch;  // Search arrives with task 6.3
}

void ContactsListScreen::onAction(const uint8_t index) {
  app.clearTapFlash();
  if (index == kNew) newContact();
}

// The first name, then the last name; either may be left empty. The other
// fields come with editing (task 5.3).
void ContactsListScreen::newContact() {
  if (!PIM_SERVICE.isOpen()) return;
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_PIM_FIRST_NAME), "", kNameMax,
                                                           InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: contact keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::PString first;
    pim::ui::titleFromTyping(text.c_str(), text.size(), first);  // may be empty
    typeLastName(std::move(first));
  });
}

void ContactsListScreen::typeLastName(pim::PString first) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_PIM_LAST_NAME), "", kNameMax,
                                                           InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: contact keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this, first = std::move(first)](const ActivityResult& result) {
    if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::Item contact;
    contact.roles = pim::kRoleContact;
    contact.firstName = first;
    pim::ui::titleFromTyping(text.c_str(), text.size(), contact.lastName);
    if (!pim::ui::contactTitle(contact, contact.title)) return;  // nothing typed
    pim::PimStore& store = PIM_SERVICE.store();
    contact.notebook = pim::ui::newItemNotebook(PIM_SERVICE.currentNotebook(pim::ui::AppSlot::Contacts), store);
    if (!store.createItem(contact)) {
      LOG_ERR("PIM", "Contact not created: %u", static_cast<unsigned>(store.lastError()));
      return;
    }
    loadContacts(contact.id, false);
  });
}

#endif  // CROSSPDA_PIM
