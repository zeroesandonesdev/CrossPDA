// Contact settings (design D31, D33): the contact view's Details and taps,
// and Contact settings... in the other views. Each edit reads the contact
// when it starts.
#if CROSSPDA_PIM
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimContacts.h>
#include <PimNoteEdit.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include "PimEditorActivity.h"
#include "PimRecordScreen.h"
#include "PimService.h"

namespace {

constexpr size_t kFieldMax = 80;   // bytes typed for a field
constexpr size_t kListedMax = 15;  // phones or emails listed, with Add after them

// Label choices in the order offered: phones, then emails.
constexpr pim::PhoneLabel kPhoneLabels[] = {pim::PhoneLabel::Mobile, pim::PhoneLabel::Work, pim::PhoneLabel::Home,
                                            pim::PhoneLabel::Main,   pim::PhoneLabel::Fax,  pim::PhoneLabel::Pager,
                                            pim::PhoneLabel::Other};
constexpr pim::EmailLabel kEmailLabels[] = {pim::EmailLabel::Other, pim::EmailLabel::Work, pim::EmailLabel::Home};

// The entry the menu showed is still at `index` (a sync may have changed the list).
bool sameEntry(const pim::PVector<pim::LabelledText>& items, const uint8_t index, const pim::PString& text) {
  return index < items.size() && items[index].text == text;
}

// Phones get the number pad; emails the address suggestions (design D40),
// so typing aids are on for emails only.
PimEditorActivity::Field fieldOf(const bool email) {
  return email ? PimEditorActivity::Field::Email : PimEditorActivity::Field::Phone;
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
constexpr int kPostcodePart = 3;  // in addressName() order
pim::PString& addressField(pim::Item& contact, const int part) {
  pim::PString* fields[] = {&contact.street, &contact.city, &contact.region, &contact.postcode, &contact.country};
  return *fields[part];
}
const pim::PString& addressField(const pim::Item& contact, const int part) {
  return addressField(const_cast<pim::Item&>(contact), part);  // only read through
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

// A custom field's shared label, or "Custom N".
pim::PString customLabelText(const int index) {
  pim::PString label = PIM_SERVICE.isOpen() ? PIM_SERVICE.store().customLabel(index) : pim::PString();
  if (label.empty()) {
    char text[24];
    snprintf(text, sizeof(text), tr(STR_PIM_CUSTOM_FORMAT), index + 1);
    label = text;
  }
  return label;
}

}  // namespace

bool PimRecordScreen::loadContact(pim::Item& contact) const {
  return PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, contact) && !contact.trashedAt &&
         contact.has(pim::kRoleContact);
}

const char* PimRecordScreen::contactPartLabel(const ContactPart part) {
  switch (part) {
    case ContactPart::FirstName:
      return tr(STR_PIM_FIRST_NAME);
    case ContactPart::LastName:
      return tr(STR_PIM_LAST_NAME);
    case ContactPart::Company:
      return tr(STR_PIM_COMPANY);
    case ContactPart::JobTitle:
      return tr(STR_PIM_JOB_TITLE);
    case ContactPart::Phones:
      return tr(STR_PIM_PHONES);
    case ContactPart::Emails:
      return tr(STR_PIM_EMAILS);
    case ContactPart::Address:
      return tr(STR_PIM_ADDRESS);
    case ContactPart::Birthday:
      return tr(STR_PIM_BIRTHDAY);
    case ContactPart::Anniversary:
      return tr(STR_PIM_ANNIVERSARY);
    case ContactPart::Postcode:
      return tr(STR_PIM_POSTCODE);
    case ContactPart::Custom:
      return tr(STR_PIM_CUSTOM_FIELD);
  }
  return "";
}

void PimRecordScreen::editContactPart(const ContactPart part) {
  pim::Item card;  // read only for the fields edited here
  const bool here = part <= ContactPart::JobTitle || part == ContactPart::Custom;
  if (here && !loadContact(card)) return;
  switch (part) {
    case ContactPart::FirstName:
      typeContactField(
          tr(STR_PIM_FIRST_NAME), card.firstName, [](const pim::Item& c) { return c.firstName; },
          [](pim::Item& c, const pim::PString& typed) {
            c.firstName = typed;
            return true;
          },
          true);
      break;
    case ContactPart::LastName:
      typeContactField(
          tr(STR_PIM_LAST_NAME), card.lastName, [](const pim::Item& c) { return c.lastName; },
          [](pim::Item& c, const pim::PString& typed) {
            c.lastName = typed;
            return true;
          },
          true);
      break;
    case ContactPart::Company:
      typeContactField(
          tr(STR_PIM_COMPANY), card.company, [](const pim::Item& c) { return c.company; },
          [](pim::Item& c, const pim::PString& typed) {
            c.company = typed;
            return true;
          },
          true);
      break;
    case ContactPart::JobTitle:
      typeContactField(
          tr(STR_PIM_JOB_TITLE), card.jobTitle, [](const pim::Item& c) { return c.jobTitle; },
          [](pim::Item& c, const pim::PString& typed) {
            c.jobTitle = typed;
            return true;
          });
      break;
    case ContactPart::Phones:
      editLabelledList(false);
      break;
    case ContactPart::Emails:
      editLabelledList(true);
      break;
    case ContactPart::Address:
      editAddress();
      break;
    case ContactPart::Birthday:
      editContactDate(true);
      break;
    case ContactPart::Anniversary:
      editContactDate(false);
      break;
    case ContactPart::Postcode:
      editPostcode();
      break;
    case ContactPart::Custom: {
      // The four fields, then Custom labels (which name them for every contact).
      pim::PString labels[4];  // short-lived: the popup copies them
      const char* options[5];
      for (uint8_t i = 0; i < 4; ++i) {
        labels[i] = menuLine(customLabelText(i).c_str(), card.custom[i]);
        options[i] = labels[i].c_str();
      }
      options[4] = tr(STR_PIM_CUSTOM_LABELS);
      showOptions(tr(STR_PIM_CUSTOM_FIELD), options, 5, 0, [this](const int choice) {
        if (choice >= 0 && choice < 4) editCustomField(static_cast<uint8_t>(choice));
        if (choice == 4) editCustomLabels();
      });
      break;
    }
  }
}

void PimRecordScreen::typeContactField(const char* title, const pim::PString& current,
                                       std::function<pim::PString(const pim::Item&)> stored,
                                       std::function<bool(pim::Item&, const pim::PString&)> set, const bool name,
                                       const bool typingAids, const PimEditorActivity::Field field) {
  std::string start(current.c_str(), current.size());
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, title, std::move(start),
                                                       PimEditorActivity::Mode::Title,
                                                       std::max(kFieldMax, current.size()), typingAids, field);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: contact field keyboard");
    return;
  }
  keyboard->editsItem(item, recordPrivate());
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, set = std::move(set), stored = std::move(stored), name,
                                               opened = current](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::PString typed;
    pim::ui::titleFromTyping(text.c_str(), text.size(), typed);  // trimmed; empty clears the field
    saveItem([this, set, stored, opened, typed, name](pim::Item& c) {
      if (stored) {
        switch (pim::ui::typedFieldSave(stored(c), opened, typed)) {
          case pim::ui::FieldSave::Same:
            return false;
          case pim::ui::FieldSave::ChangedElsewhere:
            showMessage(tr(STR_PIM_CONTACTS), tr(STR_PIM_FIELD_CHANGED_NOT_SAVED));
            return false;
          case pim::ui::FieldSave::Write:
            break;
        }
      }
      if (!set(c, typed)) return false;
      if (!name || pim::ui::contactTitle(c, c.title)) return true;
      showMessage(tr(STR_PIM_CONTACTS), tr(STR_PIM_CONTACT_NEEDS_NAME));
      return false;
    });
  });
}

const char* PimRecordScreen::phoneLabel(const uint8_t label) {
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

const char* PimRecordScreen::emailLabel(const uint8_t label) {
  switch (static_cast<pim::EmailLabel>(label)) {
    case pim::EmailLabel::Work:
      return tr(STR_PIM_WORK_EMAIL);
    case pim::EmailLabel::Home:
      return tr(STR_PIM_HOME_EMAIL);
    default:
      return tr(STR_PIM_SOURCE_EMAIL);
  }
}

void PimRecordScreen::customLabelTexts(pim::PString (&out)[4]) {
  for (int i = 0; i < 4; ++i) {
    out[i] = PIM_SERVICE.store().customLabel(i);
    if (out[i].empty()) {
      char text[24];
      snprintf(text, sizeof(text), tr(STR_PIM_CUSTOM_FORMAT), i + 1);
      out[i] = text;
    }
  }
}

const char* PimRecordScreen::contactLineLabel(const pim::ui::ContactLine& line, const pim::PString (&custom)[4]) {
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
      return custom[line.label & 3].c_str();
    case ContactField::Company:
      return tr(STR_PIM_COMPANY);
    case ContactField::JobTitle:
      return tr(STR_PIM_JOB_TITLE);
    case ContactField::Postcode:
      return tr(STR_PIM_POSTCODE);
  }
  return "";
}

// Each phone (or email) with its label, then Add.
void PimRecordScreen::editLabelledList(const bool email) {
  pim::Item card;
  if (!loadContact(card)) return;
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
  showOptions(contactPartLabel(email ? ContactPart::Emails : ContactPart::Phones), options.data(),
              static_cast<int>(options.size()), 0, [this, email, count](const int choice) {
                if (choice >= 0 && static_cast<size_t>(choice) < count) {
                  editLabelled(email, static_cast<uint8_t>(choice));
                  return;
                }
                if (static_cast<size_t>(choice) != count) return;
                // Add: the label, then the number or address (owner, 2026-12-10).
                const uint8_t first =
                    email ? static_cast<uint8_t>(kEmailLabels[0]) : static_cast<uint8_t>(kPhoneLabels[0]);
                pickContactLabel(email, first, [this, email](const uint8_t label) {
                  typeContactField(
                      email ? emailLabel(label) : phoneLabel(label), pim::PString(), nullptr,
                      [email, label](pim::Item& c, const pim::PString& typed) {
                        if (typed.empty()) return false;
                        labelledList(c, email).push_back(pim::LabelledText{label, typed});
                        return true;
                      },
                      false, email, fieldOf(email));
                });
              });
}

// One phone or email: Change, Change label or Remove. `index` is its place
// in the list, checked again when saving.
void PimRecordScreen::editLabelled(const bool email, const uint8_t index) {
  pim::Item card;
  if (!loadContact(card)) return;
  const pim::PVector<pim::LabelledText>& list = labelledList(card, email);
  if (index >= list.size()) return;
  const char* options[] = {tr(STR_PIM_CHANGE), tr(STR_PIM_CHANGE_LABEL), tr(STR_DELETE)};
  const uint8_t label = list[index].label;
  showOptions(email ? emailLabel(label) : phoneLabel(label), options, 3, 0,
              [this, email, index, label](const int choice) {
                pim::Item now;  // read again: the popup may have waited
                if (!loadContact(now)) return;
                const pim::PVector<pim::LabelledText>& shown = labelledList(now, email);
                if (index >= shown.size()) return;
                if (choice == 0) {
                  const pim::PString was = shown[index].text;
                  typeContactField(
                      email ? emailLabel(label) : phoneLabel(label), was,
                      [email, index](const pim::Item& c) {
                        // A removed entry reads as cleared: changed elsewhere.
                        const pim::PVector<pim::LabelledText>& items = labelledList(c, email);
                        return index < items.size() ? items[index].text : pim::PString();
                      },
                      [email, index, was](pim::Item& c, const pim::PString& typed) {
                        pim::PVector<pim::LabelledText>& items = labelledList(c, email);
                        if (!sameEntry(items, index, was)) return false;
                        if (typed.empty()) {
                          items.erase(items.begin() + index);
                        } else {
                          items[index].text = typed;
                        }
                        return true;
                      },
                      false, email, fieldOf(email));
                } else if (choice == 1) {
                  pickContactLabel(email, label, [this, email, index, was = shown[index].text](const uint8_t picked) {
                    saveItem([email, index, picked, was](pim::Item& c) {
                      pim::PVector<pim::LabelledText>& items = labelledList(c, email);
                      if (!sameEntry(items, index, was)) return false;
                      items[index].label = picked;
                      return true;
                    });
                  });
                } else if (choice == 2) {
                  saveItem([email, index, was = shown[index].text](pim::Item& c) {
                    pim::PVector<pim::LabelledText>& items = labelledList(c, email);
                    if (!sameEntry(items, index, was)) return false;
                    items.erase(items.begin() + index);
                    return true;
                  });
                }
              });
}

void PimRecordScreen::pickContactLabel(const bool email, const uint8_t current, std::function<void(uint8_t)> onPicked) {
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
void PimRecordScreen::editAddress() {
  pim::Item card;
  if (!loadContact(card)) return;
  pim::PString labels[kAddressParts];  // short-lived: the popup copies them
  const char* options[kAddressParts];
  for (int i = 0; i < kAddressParts; ++i) {
    const pim::PString& value = addressField(card, i);
    labels[i] = menuLine(addressName(i), i == 0 ? oneLineStreet(value) : value);
    options[i] = labels[i].c_str();
  }
  showOptions(tr(STR_PIM_ADDRESS), options, kAddressParts, 0, [this](const int choice) {
    pim::Item now;  // read again: the popup may have waited
    if (choice < 0 || choice >= kAddressParts || !loadContact(now)) return;
    const pim::PString& value = addressField(now, choice);
    typeContactField(
        addressName(choice), choice == 0 ? oneLineStreet(value) : value,
        [choice](const pim::Item& c) {
          const pim::PString& field = addressField(c, choice);
          return choice == 0 ? oneLineStreet(field) : field;
        },
        [choice](pim::Item& c, const pim::PString& typed) {
          pim::PString& field = addressField(c, choice);
          // OK on an imported street, unchanged, keeps its lines.
          if (choice == 0 && typed == oneLineStreet(field)) return false;
          field = typed;
          return true;
        },
        false, choice != kPostcodePart);
  });
}

// Postcode on its own (the owner's Details list, design D40): no typing aids.
void PimRecordScreen::editPostcode() {
  pim::Item card;
  if (!loadContact(card)) return;
  typeContactField(
      tr(STR_PIM_POSTCODE), card.postcode, [](const pim::Item& c) { return c.postcode; },
      [](pim::Item& c, const pim::PString& typed) {
        c.postcode = typed;
        return true;
      },
      false, false);
}

// Set: Change or Delete; empty: the date at once.
void PimRecordScreen::editContactDate(const bool birthday) {
  pim::Item card;
  if (!loadContact(card)) return;
  const std::optional<uint32_t>& date = birthday ? card.birthday : card.anniversary;
  if (!date) {
    typeContactDate(birthday);
    return;
  }
  const char* options[] = {tr(STR_PIM_CHANGE), tr(STR_DELETE)};
  showOptions(birthday ? tr(STR_PIM_BIRTHDAY) : tr(STR_PIM_ANNIVERSARY), options, 2, 0,
              [this, birthday](const int choice) {
                if (choice == 0) typeContactDate(birthday);
                if (choice == 1) {
                  saveItem([birthday](pim::Item& c) {
                    (birthday ? c.birthday : c.anniversary).reset();
                    return true;
                  });
                }
              });
}

// On the number pad, with its No year key (pim::ui::parseContactDate keeps
// a date without a year).
void PimRecordScreen::typeContactDate(const bool birthday) {
  pim::Item card;
  if (!loadContact(card)) return;
  const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
  const std::optional<uint32_t>& date = birthday ? card.birthday : card.anniversary;
  char start[pim::ui::kDateTextSize] = "";
  if (date) {
    pim::ui::formatDate(start, sizeof(start), *date, pim::ui::DateStyle::Numeric, order, pim::ui::kEnglishDateNames);
  }
  const char* title = birthday ? tr(STR_PIM_BIRTHDAY) : tr(STR_PIM_ANNIVERSARY);
  auto keyboard =
      makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, title, start, PimEditorActivity::Mode::Title,
                                           pim::ui::kDatePatternSize, false, PimEditorActivity::Field::Date);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: date pad");
    return;
  }
  keyboard->offerNoYear();  // owner 2026-12-15: a birthday may have no year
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
    saveItem([birthday, typed](pim::Item& c) {
      (birthday ? c.birthday : c.anniversary) = typed;
      return true;
    });
  });
}

void PimRecordScreen::editCustomField(const uint8_t index) {
  pim::Item card;
  if (!loadContact(card)) return;
  const uint8_t field = index & 3;
  typeContactField(
      customLabelText(field).c_str(), card.custom[field], [field](const pim::Item& c) { return c.custom[field]; },
      [field](pim::Item& c, const pim::PString& typed) {
        c.custom[field] = typed;
        return true;
      });
}

// The four shared labels (spec "Custom contact field labels are shared"):
// renaming one changes no contact's values; an empty name goes back to
// "Custom N".
void PimRecordScreen::editCustomLabels() {
  const char* options[4];
  pim::PString labels[4];  // kept until the popup has copied them
  for (uint8_t i = 0; i < 4; ++i) {
    labels[i] = customLabelText(i);
    options[i] = labels[i].c_str();
  }
  showOptions(tr(STR_PIM_CUSTOM_LABELS), options, 4, 0, [this](const int choice) {
    if (choice < 0 || choice >= 4 || !PIM_SERVICE.isOpen()) return;
    const pim::PString current = PIM_SERVICE.store().customLabel(choice);
    std::string start(current.c_str(), current.size());
    auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, customLabelText(choice).c_str(),
                                                         std::move(start), PimEditorActivity::Mode::Title, 40);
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
      reload();
    });
  });
}

#endif  // CROSSPDA_PIM
