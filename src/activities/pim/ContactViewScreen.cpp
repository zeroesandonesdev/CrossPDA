#if CROSSPDA_PIM

#include "ContactViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include "PimNavigation.h"
#include "PimService.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kSide = 16;
constexpr int16_t kTop = 12;
constexpr int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif
constexpr int16_t kGap = 8;
constexpr int16_t kLabelWidth = 136;  // "Anniversary", "Home email" in the small font
constexpr int16_t kArrowWidth = 64;
constexpr uint8_t kMaxBlocks = 64;  // field lines drawn; more are left out
constexpr size_t kFieldMax = 80;    // bytes typed for a field
constexpr size_t kListedMax = 15;   // phones or emails listed, with Add after them

// Label choices in the order offered: phones, then emails.
constexpr pim::PhoneLabel kPhoneLabels[] = {pim::PhoneLabel::Mobile, pim::PhoneLabel::Work, pim::PhoneLabel::Home,
                                            pim::PhoneLabel::Main,   pim::PhoneLabel::Fax,  pim::PhoneLabel::Pager,
                                            pim::PhoneLabel::Other};
constexpr pim::EmailLabel kEmailLabels[] = {pim::EmailLabel::Other, pim::EmailLabel::Work, pim::EmailLabel::Home};

// The entry the menu showed is still at `index` (a sync may have changed the list).
bool sameEntry(const pim::PVector<pim::LabelledText>& items, const uint8_t index, const pim::PString& text) {
  return index < items.size() && items[index].text == text;
}

pim::PVector<pim::LabelledText>& labelledList(pim::Item& contact, const bool email) {
  return email ? contact.emails : contact.phones;
}
const pim::PVector<pim::LabelledText>& labelledList(const pim::Item& contact, const bool email) {
  return email ? contact.emails : contact.phones;
}

// "Label: value" for a menu; whole, so no character is cut.
pim::PString menuLine(const char* label, const pim::PString& value) {
  pim::PString line(label);
  line += ": ";
  line += value;
  return line;
}

// The address fields in menu order: Street, City, Region, Postcode, Country.
constexpr int kAddressParts = 5;
pim::PString& addressField(pim::Item& contact, const int part) {
  pim::PString* fields[] = {&contact.street, &contact.city, &contact.region, &contact.postcode, &contact.country};
  return *fields[part];
}
const char* addressName(const int part) {
  const char* names[] = {tr(STR_PIM_STREET), tr(STR_PIM_CITY), tr(STR_PIM_REGION), tr(STR_PIM_POSTCODE),
                         tr(STR_PIM_COUNTRY)};
  return names[part];
}

// One typed line can't hold an imported street's lines: they are joined by ", ".
pim::PString oneLineStreet(const pim::PString& street) {
  pim::PString out;
  for (const char c : street) {
    if (c == '\n') {
      out += ", ";
    } else {
      out += c;
    }
  }
  return out;
}

uint32_t today() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  return PIM_SERVICE.localNow(date, seconds) ? date : 0;
}

}  // namespace

ContactViewScreen::ContactViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                                     const pim::ui::AppSlot app)
    : PimRecordScreen("PimContactView", renderer, mappedInput, app, item) {}

const char* ContactViewScreen::title() const { return tr(STR_PIM_CONTACTS); }

void ContactViewScreen::onEnterScreen() {
  app.on(kPageAction, &ContactViewScreen::onEvent, this);
  app.on(kFieldAction, &ContactViewScreen::onEvent, this);
  registerLinked();
  // Back from a followed link returns to the page it was on (spec "Following a link and coming back").
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  if (!history.empty() && history.top().item == item) {
    page = static_cast<uint16_t>(std::clamp<int64_t>(history.top().anchor.time, 0, UINT16_MAX));
  }
  load();
}

void ContactViewScreen::load() {
  pim::Item contact;
  const bool ok = PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, contact) && !contact.trashedAt &&
                  (contact.roles & pim::kRoleContact);
  pim::PString shownSubtitle;
  pim::PVector<pim::ui::ContactLine> shownLines;
  pim::PString labels[4];
  if (ok) {
    pim::ui::contactSubtitle(contact, shownSubtitle);
    pim::ui::contactLines(contact, PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames, shownLines);
    for (int i = 0; i < 4; ++i) {
      labels[i] = PIM_SERVICE.store().customLabel(i);  // all four: editing lists them
      if (labels[i].empty()) {
        char text[24];
        snprintf(text, sizeof(text), tr(STR_PIM_CUSTOM_FORMAT), i + 1);
        labels[i] = text;
      }
    }
  }
  notebook = contact.notebook;
  loadLinked();
  {
    RenderLock lock;
    found = ok;
    name.swap(contact.title);
    subtitle.swap(shownSubtitle);
    lines.swap(shownLines);
    notes.swap(contact.body);
    for (int i = 0; i < 4; ++i) customLabels[i].swap(labels[i]);
    drawn = false;
  }
  card = std::move(contact);  // title and body were swapped out above; the menus don't read them
  requestUpdate();
}

// Spec "Record action bar": a new item of the app the contact was opened
// from, in its notebook.
void ContactViewScreen::onNew() {
  if (!PIM_SERVICE.isOpen() || !found) return;
  const pim::RecordId into = pim::ui::newItemNotebook(notebook, PIM_SERVICE.store());
  switch (appSlot()) {
    case pim::ui::AppSlot::Notes:
      newNote(into);
      break;
    case pim::ui::AppSlot::Tasks:
      newTask(into);
      break;
    case pim::ui::AppSlot::Calendar:
      newAppointment(today(), into);
      break;
    default:
      newContact(into, [this](const pim::RecordId& id) {
        PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenContactView, appSlot(), id);
      });
      break;
  }
}

// Every field, empty ones too (design D31), Add note and Link (D32).
void ContactViewScreen::onDetails() {
  if (!found) return;
  constexpr int kCount = static_cast<int>(EditPart::Link) + 1;
  const char* options[kCount];
  for (int i = 0; i < kCount; ++i) options[i] = partLabel(static_cast<EditPart>(i));
  showOptions(tr(STR_DETAILS), options, kCount, 0, [this](const int choice) {
    if (choice >= 0 && choice < kCount) edit(static_cast<EditPart>(choice));
  });
}

const char* ContactViewScreen::partLabel(const EditPart part) {
  switch (part) {
    case EditPart::FirstName:
      return tr(STR_PIM_FIRST_NAME);
    case EditPart::LastName:
      return tr(STR_PIM_LAST_NAME);
    case EditPart::Company:
      return tr(STR_PIM_COMPANY);
    case EditPart::JobTitle:
      return tr(STR_PIM_JOB_TITLE);
    case EditPart::Phones:
      return tr(STR_PIM_PHONES);
    case EditPart::Emails:
      return tr(STR_PIM_EMAILS);
    case EditPart::Address:
      return tr(STR_PIM_ADDRESS);
    case EditPart::Birthday:
      return tr(STR_PIM_BIRTHDAY);
    case EditPart::Anniversary:
      return tr(STR_PIM_ANNIVERSARY);
    case EditPart::Custom:
      return tr(STR_PIM_CUSTOM_FIELDS);
    case EditPart::CustomLabels:
      return tr(STR_PIM_CUSTOM_LABELS);
    case EditPart::AddNote:
      return tr(STR_PIM_ADD_NOTE);
    case EditPart::Link:
      return tr(STR_PIM_LINK);
  }
  return "";
}

void ContactViewScreen::edit(const EditPart part) {
  switch (part) {
    case EditPart::FirstName:
      typeField(
          tr(STR_PIM_FIRST_NAME), card.firstName,
          [](pim::Item& c, const pim::PString& typed) {
            c.firstName = typed;
            return true;
          },
          true);
      break;
    case EditPart::LastName:
      typeField(
          tr(STR_PIM_LAST_NAME), card.lastName,
          [](pim::Item& c, const pim::PString& typed) {
            c.lastName = typed;
            return true;
          },
          true);
      break;
    case EditPart::Company:
      typeField(
          tr(STR_PIM_COMPANY), card.company,
          [](pim::Item& c, const pim::PString& typed) {
            c.company = typed;
            return true;
          },
          true);
      break;
    case EditPart::JobTitle:
      typeField(tr(STR_PIM_JOB_TITLE), card.jobTitle, [](pim::Item& c, const pim::PString& typed) {
        c.jobTitle = typed;
        return true;
      });
      break;
    case EditPart::Phones:
      editLabelledList(false);
      break;
    case EditPart::Emails:
      editLabelledList(true);
      break;
    case EditPart::Address:
      editAddress();
      break;
    case EditPart::Birthday:
      editDate(true);
      break;
    case EditPart::Anniversary:
      editDate(false);
      break;
    case EditPart::Custom: {
      pim::PString labels[4];  // short-lived: the popup copies them
      const char* options[4];
      for (uint8_t i = 0; i < 4; ++i) {
        labels[i] = menuLine(customLabels[i].c_str(), card.custom[i]);
        options[i] = labels[i].c_str();
      }
      showOptions(tr(STR_PIM_CUSTOM_FIELDS), options, 4, 0, [this](const int choice) {
        if (choice >= 0 && choice < 4) editCustomField(static_cast<uint8_t>(choice));
      });
      break;
    }
    case EditPart::CustomLabels:
      editCustomLabels();
      break;
    case EditPart::AddNote:
      addNote();
      break;
    case EditPart::Link:
      showLinkPicker(pim::kRoleContact);
      break;
  }
}

void ContactViewScreen::editLine(const int16_t line) {
  if (line == kNameLine) {
    const char* options[] = {partLabel(EditPart::FirstName), partLabel(EditPart::LastName),
                             partLabel(EditPart::Company), partLabel(EditPart::JobTitle)};
    showOptions(tr(STR_PIM_CONTACTS), options, 4, 0, [this](const int choice) {
      if (choice >= 0 && choice < 4) edit(static_cast<EditPart>(choice));
    });
    return;
  }
  // The loop task is the only writer of `lines`, so it reads without the lock.
  if (line < 0 || static_cast<size_t>(line) >= lines.size()) return;
  const pim::ui::ContactLine& tapped = lines[line];
  switch (tapped.field) {
    case pim::ui::ContactField::Phone:
      editLabelled(false, tapped.index);
      break;
    case pim::ui::ContactField::Email:
      editLabelled(true, tapped.index);
      break;
    case pim::ui::ContactField::Address:
      editAddress();
      break;
    case pim::ui::ContactField::Birthday:
      editDate(true);
      break;
    case pim::ui::ContactField::Anniversary:
      editDate(false);
      break;
    case pim::ui::ContactField::Custom:
      editCustomField(tapped.label & 3);
      break;
  }
}

void ContactViewScreen::typeField(const char* title, const pim::PString& current,
                                  std::function<bool(pim::Item&, const pim::PString&)> set, const bool name) {
  std::string start(current.c_str(), current.size());
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, title, std::move(start),
                                                           std::max(kFieldMax, current.size()), InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: contact field keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, set = std::move(set), name](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::PString typed;
    pim::ui::titleFromTyping(text.c_str(), text.size(), typed);  // trimmed; empty clears the field
    saveChange([this, set, typed, name](pim::Item& c) {
      if (!set(c, typed)) return false;
      if (!name || pim::ui::contactTitle(c, c.title)) return true;
      showMessage(tr(STR_PIM_CONTACTS), tr(STR_PIM_CONTACT_NEEDS_NAME));
      return false;
    });
  });
}

const char* ContactViewScreen::phoneLabel(const uint8_t label) {
  switch (static_cast<pim::PhoneLabel>(label)) {
    case pim::PhoneLabel::Work:
      return tr(STR_PIM_WORK_PHONE);
    case pim::PhoneLabel::Home:
      return tr(STR_PIM_HOME_PHONE);
    case pim::PhoneLabel::Mobile:
      return tr(STR_PIM_MOBILE);
    case pim::PhoneLabel::Main:
      return tr(STR_PIM_MAIN_PHONE);
    case pim::PhoneLabel::Fax:
      return tr(STR_PIM_FAX);
    case pim::PhoneLabel::Pager:
      return tr(STR_PIM_PAGER);
    default:
      return tr(STR_PIM_PHONE);
  }
}

const char* ContactViewScreen::emailLabel(const uint8_t label) {
  switch (static_cast<pim::EmailLabel>(label)) {
    case pim::EmailLabel::Work:
      return tr(STR_PIM_WORK_EMAIL);
    case pim::EmailLabel::Home:
      return tr(STR_PIM_HOME_EMAIL);
    default:
      return tr(STR_PIM_SOURCE_EMAIL);
  }
}

// Each phone (or email) with its label, then Add.
void ContactViewScreen::editLabelledList(const bool email) {
  const pim::PVector<pim::LabelledText>& list = labelledList(card, email);
  const size_t count = std::min(list.size(), kListedMax);
  pim::PVector<pim::PString> labels;  // short-lived, in PSRAM: the popup copies them
  labels.reserve(count + 1);
  for (size_t i = 0; i < count; ++i) {
    labels.push_back(menuLine(email ? emailLabel(list[i].label) : phoneLabel(list[i].label), list[i].text));
  }
  labels.emplace_back(email ? tr(STR_PIM_ADD_EMAIL) : tr(STR_PIM_ADD_PHONE));
  std::vector<const char*> options;
  options.reserve(labels.size());
  for (const pim::PString& label : labels) options.push_back(label.c_str());
  showOptions(partLabel(email ? EditPart::Emails : EditPart::Phones), options.data(), static_cast<int>(options.size()),
              0, [this, email, count](const int choice) {
                if (choice >= 0 && static_cast<size_t>(choice) < count) {
                  editLabelled(email, static_cast<uint8_t>(choice));
                  return;
                }
                if (static_cast<size_t>(choice) != count) return;
                // Add: the label, then the number or address (owner, 2026-12-10).
                const uint8_t first =
                    email ? static_cast<uint8_t>(kEmailLabels[0]) : static_cast<uint8_t>(kPhoneLabels[0]);
                pickLabel(email, first, [this, email](const uint8_t label) {
                  typeField(email ? emailLabel(label) : phoneLabel(label), pim::PString(),
                            [email, label](pim::Item& c, const pim::PString& typed) {
                              if (typed.empty()) return false;
                              labelledList(c, email).push_back(pim::LabelledText{label, typed});
                              return true;
                            });
                });
              });
}

// One phone or email: Change, Change label or Remove. `index` is its place
// in the list, checked again when saving.
void ContactViewScreen::editLabelled(const bool email, const uint8_t index) {
  const pim::PVector<pim::LabelledText>& list = labelledList(card, email);
  if (index >= list.size()) return;
  const char* options[] = {tr(STR_PIM_CHANGE), tr(STR_PIM_CHANGE_LABEL), tr(STR_DELETE)};
  const uint8_t label = list[index].label;
  showOptions(email ? emailLabel(label) : phoneLabel(label), options, 3, 0,
              [this, email, index, label](const int choice) {
                const pim::PVector<pim::LabelledText>& shown = labelledList(card, email);
                if (index >= shown.size()) return;
                if (choice == 0) {
                  const pim::PString was = shown[index].text;
                  typeField(email ? emailLabel(label) : phoneLabel(label), was,
                            [email, index, was](pim::Item& c, const pim::PString& typed) {
                              pim::PVector<pim::LabelledText>& items = labelledList(c, email);
                              if (!sameEntry(items, index, was)) return false;
                              if (typed.empty()) {
                                items.erase(items.begin() + index);
                              } else {
                                items[index].text = typed;
                              }
                              return true;
                            });
                } else if (choice == 1) {
                  pickLabel(email, label, [this, email, index, was = shown[index].text](const uint8_t picked) {
                    saveChange([email, index, picked, was](pim::Item& c) {
                      pim::PVector<pim::LabelledText>& items = labelledList(c, email);
                      if (!sameEntry(items, index, was)) return false;
                      items[index].label = picked;
                      return true;
                    });
                  });
                } else if (choice == 2) {
                  saveChange([email, index, was = shown[index].text](pim::Item& c) {
                    pim::PVector<pim::LabelledText>& items = labelledList(c, email);
                    if (!sameEntry(items, index, was)) return false;
                    items.erase(items.begin() + index);
                    return true;
                  });
                }
              });
}

void ContactViewScreen::pickLabel(const bool email, const uint8_t current, std::function<void(uint8_t)> onPicked) {
  const char* options[7];
  uint8_t values[7];
  int count = 0;
  int selected = 0;
  if (email) {
    for (const pim::EmailLabel label : kEmailLabels) {
      values[count] = static_cast<uint8_t>(label);
      options[count++] = emailLabel(static_cast<uint8_t>(label));
    }
  } else {
    for (const pim::PhoneLabel label : kPhoneLabels) {
      values[count] = static_cast<uint8_t>(label);
      options[count++] = phoneLabel(static_cast<uint8_t>(label));
    }
  }
  for (int i = 0; i < count; ++i) {
    if (values[i] == current) selected = i;
  }
  // The choice indexes the fixed label order above.
  showOptions(tr(STR_PIM_LABEL), options, count, selected, [email, onPicked = std::move(onPicked)](const int choice) {
    if (email && choice >= 0 && choice < static_cast<int>(std::size(kEmailLabels))) {
      onPicked(static_cast<uint8_t>(kEmailLabels[choice]));
    } else if (!email && choice >= 0 && choice < static_cast<int>(std::size(kPhoneLabels))) {
      onPicked(static_cast<uint8_t>(kPhoneLabels[choice]));
    }
  });
}

// Street, City, Region, Postcode, Country, each with its value.
void ContactViewScreen::editAddress() {
  pim::PString labels[kAddressParts];  // short-lived: the popup copies them
  const char* options[kAddressParts];
  for (int i = 0; i < kAddressParts; ++i) {
    const pim::PString& value = addressField(card, i);
    labels[i] = menuLine(addressName(i), i == 0 ? oneLineStreet(value) : value);
    options[i] = labels[i].c_str();
  }
  showOptions(tr(STR_PIM_ADDRESS), options, kAddressParts, 0, [this](const int choice) {
    if (choice < 0 || choice >= kAddressParts) return;
    const pim::PString& value = addressField(card, choice);
    typeField(addressName(choice), choice == 0 ? oneLineStreet(value) : value,
              [choice](pim::Item& c, const pim::PString& typed) {
                pim::PString& field = addressField(c, choice);
                // OK on an imported street, unchanged, keeps its lines.
                if (choice == 0 && typed == oneLineStreet(field)) return false;
                field = typed;
                return true;
              });
  });
}

// Set: Change or Delete; empty: the date at once.
void ContactViewScreen::editDate(const bool birthday) {
  const std::optional<uint32_t>& date = birthday ? card.birthday : card.anniversary;
  if (!date) {
    typeDate(birthday);
    return;
  }
  const char* options[] = {tr(STR_PIM_CHANGE), tr(STR_DELETE)};
  showOptions(birthday ? tr(STR_PIM_BIRTHDAY) : tr(STR_PIM_ANNIVERSARY), options, 2, 0,
              [this, birthday](const int choice) {
                if (choice == 0) typeDate(birthday);
                if (choice == 1) {
                  saveChange([birthday](pim::Item& c) {
                    (birthday ? c.birthday : c.anniversary).reset();
                    return true;
                  });
                }
              });
}

// The year may be left out (pim::ui::parseContactDate).
void ContactViewScreen::typeDate(const bool birthday) {
  const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
  const std::optional<uint32_t>& date = birthday ? card.birthday : card.anniversary;
  char start[pim::ui::kDateTextSize] = "";
  if (date) {
    pim::ui::formatDate(start, sizeof(start), *date, pim::ui::DateStyle::Numeric, order, pim::ui::kEnglishDateNames);
  }
  const char* title = birthday ? tr(STR_PIM_BIRTHDAY) : tr(STR_PIM_ANNIVERSARY);
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, title, start, 20, InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: date keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, birthday, title, order](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    uint32_t typed = 0;
    if (!pim::ui::parseContactDate(text.c_str(), text.size(), order, today(), typed)) {
      char message[80];
      snprintf(message, sizeof(message), tr(STR_PIM_NOT_A_DATE_FORMAT), text.c_str());
      showMessage(title, message);
      return;
    }
    saveChange([birthday, typed](pim::Item& c) {
      (birthday ? c.birthday : c.anniversary) = typed;
      return true;
    });
  });
}

void ContactViewScreen::editCustomField(const uint8_t index) {
  const uint8_t field = index & 3;
  typeField(customLabels[field].c_str(), card.custom[field], [field](pim::Item& c, const pim::PString& typed) {
    c.custom[field] = typed;
    return true;
  });
}

// The four shared labels (spec "Custom contact field labels are shared"):
// renaming one changes no contact's values; an empty name goes back to
// "Custom N".
void ContactViewScreen::editCustomLabels() {
  const char* options[4];
  for (uint8_t i = 0; i < 4; ++i) options[i] = customLabels[i].c_str();
  showOptions(tr(STR_PIM_CUSTOM_LABELS), options, 4, 0, [this](const int choice) {
    if (choice < 0 || choice >= 4 || !PIM_SERVICE.isOpen()) return;
    const pim::PString current = PIM_SERVICE.store().customLabel(choice);
    std::string start(current.c_str(), current.size());
    auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, customLabels[choice].c_str(),
                                                             std::move(start), 40, InputType::Text);
    if (!keyboard) {
      LOG_ERR("PIM", "OOM: label keyboard");
      return;
    }
    app.clearTapFlash();
    startActivityForResult(std::move(keyboard), [this, choice](const ActivityResult& result) {
      if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
      const std::string& text = std::get<KeyboardResult>(result.data).text;
      pim::PString typed;
      pim::ui::titleFromTyping(text.c_str(), text.size(), typed);
      if (!PIM_SERVICE.store().setCustomLabel(choice, typed)) LOG_ERR("PIM", "Custom label not saved");
      load();
    });
  });
}

bool ContactViewScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action != pim::ui::ButtonAction::Previous && action != pim::ui::ButtonAction::Next) return false;
  turnPage(action == pim::ui::ButtonAction::Next ? 1 : -1);
  return true;
}

void ContactViewScreen::turnPage(const int delta) {
  {
    RenderLock lock;
    // A reload may have left fewer pages: start from the one shown.
    const int next = std::min<int>(page, pageCount - 1) + delta;
    if (next < 0 || next >= pageCount) return;
    page = static_cast<uint16_t>(next);
    drawn = false;
  }
  // The anchor's time holds the page shown.
  pim::ui::ScrollAnchor anchor;
  anchor.time = page;
  if (!PIM_SERVICE.history().empty()) PIM_SERVICE.history().setAnchor(anchor);
  requestUpdate();
}

void ContactViewScreen::onEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ContactViewScreen*>(user);
  if (!self->drawn || !self->found) return;
  if (event.action == kPageAction) {
    self->app.clearTapFlash();
    self->turnPage(event.value);
  } else if (event.action == kFieldAction) {
    self->editLine(event.value);
  }
}

const char* ContactViewScreen::lineLabel(const pim::ui::ContactLine& line) const {
  using pim::ui::ContactField;
  switch (line.field) {
    case ContactField::Phone:
      return phoneLabel(line.label);
    case ContactField::Email:
      return emailLabel(line.label);
    case ContactField::Address:
      return line.continued ? "" : tr(STR_PIM_ADDRESS);
    case ContactField::Birthday:
      return tr(STR_PIM_BIRTHDAY);
    case ContactField::Anniversary:
      return tr(STR_PIM_ANNIVERSARY);
    case ContactField::Custom:
      return customLabels[line.label & 3].c_str();
  }
  return "";
}

void ContactViewScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  auto& target = screen.target();
  if (!found) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    target.text(content, tr(STR_PIM_CONTACT_GONE), style);
    return;
  }
  const fui::TextStyle body = screen.theme().bodyText;
  const fui::TextStyle small = screen.theme().smallText;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t smallHeight = target.lineHeight(small.font);
  const auto headingHeight = static_cast<int16_t>(renderer.getLineHeight(kTitleFont));
  const auto left = static_cast<int16_t>(content.x + kSide);
  const auto width = static_cast<int16_t>(content.width - 2 * kSide);
  const auto lineStep = static_cast<int16_t>(bodyHeight + kGap);

  // Blocks: each field line, then the notes, then the linked items.
  const size_t fieldCount = std::min<size_t>(lines.size(), kMaxBlocks);
  int16_t heights[kMaxBlocks + 2];
  size_t count = 0;
  for (size_t i = 0; i < fieldCount; ++i) heights[count++] = lineStep;
  const size_t notesBlock = notes.empty() ? SIZE_MAX : count;
  if (!notes.empty()) heights[count++] = static_cast<int16_t>(smallHeight * 3 + kGap);
  const int16_t linkedRows = linkedHeight();
  const size_t linkedBlock = linkedRows > 0 ? count : SIZE_MAX;
  if (linkedRows > 0) heights[count++] = linkedRows;

  const auto headHeight =
      static_cast<int16_t>(headingHeight + kGap + (subtitle.empty() ? 0 : bodyHeight + kGap) + kGap);
  const auto pageHeight = static_cast<int16_t>(content.height - kTop);
  uint16_t starts[kMaxBlocks + 3];
  uint16_t pages =
      pim::ui::pageStarts(heights, count, static_cast<int16_t>(pageHeight - headHeight), pageHeight, starts);
  if (pages > 1) {  // room for the arrows at the bottom
    const auto arrowsHeight = static_cast<int16_t>(pim::ui::kMinTouchSize);
    pages = pim::ui::pageStarts(heights, count, static_cast<int16_t>(pageHeight - headHeight - arrowsHeight),
                                static_cast<int16_t>(pageHeight - arrowsHeight), starts);
  }
  pageCount = pages;
  const uint16_t shown = std::min<uint16_t>(page, static_cast<uint16_t>(pages - 1));
  const size_t from = starts[shown];
  const size_t to = shown + 1 < pages ? starts[shown + 1] : count;

  auto y = static_cast<int16_t>(content.y + kTop);
  if (shown == 0) {
    screen.frame().hit(fui::Rect{content.x, y, content.width, static_cast<int16_t>(headHeight - kGap)}, kFieldAction,
                       kNameLine, fui::InputTouch);
    const char* shownName = name.empty() ? tr(STR_PIM_UNTITLED) : name.c_str();
    renderer.drawText(kTitleFont, left, y,
                      renderer.truncatedText(kTitleFont, shownName, width, EpdFontFamily::BOLD).c_str(), true,
                      EpdFontFamily::BOLD);
    y = static_cast<int16_t>(y + headingHeight + kGap);
    if (!subtitle.empty()) {
      target.text(fui::Rect{left, y, width, bodyHeight}, subtitle.c_str(), body);
      y = static_cast<int16_t>(y + bodyHeight + kGap);
    }
    y = static_cast<int16_t>(y + kGap);
  }

  const auto valueX = static_cast<int16_t>(left + kLabelWidth);
  const auto valueWidth = static_cast<int16_t>(width - kLabelWidth);
  for (size_t i = from; i < to; ++i) {
    if (i < fieldCount) {
      const pim::ui::ContactLine& line = lines[i];
      const char* label = lineLabel(line);
      // The label is set on the value's baseline: small text, lower in the line.
      target.text(fui::Rect{left, static_cast<int16_t>(y + bodyHeight - smallHeight), kLabelWidth, smallHeight}, label,
                  small);
      target.text(fui::Rect{valueX, y, valueWidth, bodyHeight}, line.text.c_str(), body);
      screen.frame().hit(fui::Rect{content.x, y, content.width, lineStep}, kFieldAction, static_cast<int16_t>(i),
                         fui::InputTouch);
    } else if (i == notesBlock) {
      fui::TextStyle text = small;
      text.maxLines = 3;
      target.text(fui::Rect{left, y, width, static_cast<int16_t>(smallHeight * 3)}, notes.c_str(), text);
    } else if (i == linkedBlock) {
      drawLinked(screen, fui::Rect{content.x, y, content.width, linkedRows});
    }
    y = static_cast<int16_t>(y + heights[i]);
  }

  if (pages > 1) {
    // Page arrows at the bottom right, and "2/3" beside them (owner, 2026-12-10).
    const auto size = static_cast<int16_t>(pim::ui::kMinTouchSize);
    const auto top = static_cast<int16_t>(content.y + content.height - size);
    const auto right = static_cast<int16_t>(content.x + content.width - kSide);
    char where[12];
    snprintf(where, sizeof(where), "%u/%u", static_cast<unsigned>(shown + 1), static_cast<unsigned>(pages));
    fui::TextStyle pageStyle = small;
    pageStyle.align = fui::TextAlign::Right;
    target.text(fui::Rect{left, static_cast<int16_t>(top + (size - smallHeight) / 2),
                          static_cast<int16_t>(right - 2 * kArrowWidth - kGap - left), smallHeight},
                where, pageStyle);
    const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
    for (int d = -1; d <= 1; d += 2) {
      const fui::Rect cell{static_cast<int16_t>(d < 0 ? right - 2 * kArrowWidth : right - kArrowWidth), top,
                           kArrowWidth, size};
      const auto cx = static_cast<int16_t>(cell.x + cell.width / 2);
      const auto cy = static_cast<int16_t>(cell.y + cell.height / 2);
      constexpr int16_t kHalf = 12;
      if (d < 0) {
        target.triangle(fui::Point{cx, static_cast<int16_t>(cy - kHalf / 2 - 2)},
                        fui::Point{static_cast<int16_t>(cx - kHalf), static_cast<int16_t>(cy + kHalf / 2)},
                        fui::Point{static_cast<int16_t>(cx + kHalf), static_cast<int16_t>(cy + kHalf / 2)}, ink);
      } else {
        target.triangle(fui::Point{static_cast<int16_t>(cx - kHalf), static_cast<int16_t>(cy - kHalf / 2)},
                        fui::Point{static_cast<int16_t>(cx + kHalf), static_cast<int16_t>(cy - kHalf / 2)},
                        fui::Point{cx, static_cast<int16_t>(cy + kHalf / 2 + 2)}, ink);
      }
      const bool can = d < 0 ? shown > 0 : shown + 1 < pages;
      if (can) {
        screen.frame().hit(cell, kPageAction, static_cast<int16_t>(d), fui::InputTouch);
      } else {
        greyOut(cell);
      }
    }
  }
}

#endif  // CROSSPDA_PIM
