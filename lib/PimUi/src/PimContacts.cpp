#include "PimContacts.h"

#include <algorithm>
#include <cstring>

#include "PimTaskEdit.h"

namespace pim::ui {

namespace {

char upper(const char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; }

struct Part {
  const char* text;
  size_t size;
};

// The sort key: the last name, then the first name.
void keyOf(const ItemSummary& s, Part& first, Part& second) {
  const size_t at = std::min<size_t>(s.lastNameAt, s.title.size());
  first = {s.title.c_str() + at, s.title.size() - at};
  second = {s.title.c_str(), at > 0 ? at - 1 : 0};  // without the space
}

int compareParts(const Part& a, const Part& b) {
  const size_t n = std::min(a.size, b.size);
  for (size_t i = 0; i < n; ++i) {
    const char x = upper(a.text[i]);
    const char y = upper(b.text[i]);
    if (x != y) return static_cast<unsigned char>(x) < static_cast<unsigned char>(y) ? -1 : 1;
  }
  return a.size == b.size ? 0 : (a.size < b.size ? -1 : 1);
}

}  // namespace

bool contactTitle(const Item& contact, PString& out) {
  out.clear();
  if (!contact.firstName.empty() && !contact.lastName.empty()) {
    out = contact.firstName;
    out += ' ';
    out += contact.lastName;
  } else if (!contact.firstName.empty() || !contact.lastName.empty()) {
    out = contact.firstName.empty() ? contact.lastName : contact.firstName;
  } else {
    out = contact.company;
  }
  return !out.empty();
}

bool contactBefore(const ItemSummary& a, const ItemSummary& b) {
  Part a1, a2, b1, b2;
  keyOf(a, a1, a2);
  keyOf(b, b1, b2);
  int order = compareParts(a1, b1);
  if (order == 0) order = compareParts(a2, b2);
  if (order == 0) return a.id < b.id;  // stable for equal names
  return order < 0;
}

PVector<RecordId> sortedContacts(const PimStore& store, const RecordId& notebook) {
  const PVector<RecordId> ids =
      isZeroId(notebook) ? store.itemsWithRole(kRoleContact) : store.itemsInNotebook(notebook, kRoleContact);
  // Looked up once each: a lookup per comparison costs more than the sort.
  PVector<const ItemSummary*> summaries;
  summaries.reserve(ids.size());
  for (const RecordId& id : ids) {
    const ItemSummary* s = store.summary(id);
    if (s != nullptr && !s->is(ItemSummary::kTrashed)) summaries.push_back(s);
  }
  std::sort(summaries.begin(), summaries.end(),
            [](const ItemSummary* a, const ItemSummary* b) { return contactBefore(*a, *b); });
  PVector<RecordId> out;
  out.reserve(summaries.size());
  for (const ItemSummary* s : summaries) out.push_back(s->id);
  return out;
}

void contactListName(const ItemSummary& contact, PString& out) {
  const size_t at = std::min<size_t>(contact.lastNameAt, contact.title.size());
  if (at == 0) {
    out = contact.title;
    return;
  }
  out.assign(contact.title.c_str() + at, contact.title.size() - at);
  out += ", ";
  out.append(contact.title.c_str(), at - 1);
}

char contactLetter(const ItemSummary& contact) {
  const size_t at = std::min<size_t>(contact.lastNameAt, contact.title.size());
  if (at >= contact.title.size()) return '#';
  const char c = upper(contact.title[at]);
  return c >= 'A' && c <= 'Z' ? c : '#';
}

size_t firstInPair(const PVector<char>& letters, const uint8_t pair) {
  const char from = static_cast<char>('A' + pair * 2);
  const char to = static_cast<char>(from + 1);
  for (size_t i = 0; i < letters.size(); ++i) {
    const char c = letters[i];
    if (c >= from && c <= to) return i;
  }
  return letters.size();
}

void contactSubtitle(const Item& contact, PString& out) {
  out.clear();
  if (!contact.company.empty() && contact.company != contact.title) out = contact.company;
  if (!contact.jobTitle.empty()) {
    if (!out.empty()) out += " \xC2\xB7 ";  // a middle dot
    out += contact.jobTitle;
  }
}

namespace {

void addLine(PVector<ContactLine>& out, const ContactField field, const uint8_t label, const char* text,
             const size_t size, const bool continued = false) {
  ContactLine line;
  line.field = field;
  line.label = label;
  line.continued = continued;
  line.text.assign(text, size);
  out.push_back(std::move(line));
}

void addDate(PVector<ContactLine>& out, const ContactField field, const std::optional<uint32_t>& date,
             const DateOrder order, const DateNames& names) {
  if (!date) return;
  char text[kDateTextSize];
  const size_t size = formatDate(text, sizeof(text), *date, DateStyle::Date, order, names);
  addLine(out, field, 0, text, size);
}

}  // namespace

void contactLines(const Item& contact, const DateOrder order, const DateNames& names, PVector<ContactLine>& out) {
  out.clear();
  const auto addLabelled = [&out](const PVector<LabelledText>& list, const ContactField field) {
    for (size_t i = 0; i < list.size() && i <= UINT8_MAX; ++i) {
      if (list[i].text.empty()) continue;
      addLine(out, field, list[i].label, list[i].text.c_str(), list[i].text.size());
      out.back().index = static_cast<uint8_t>(i);
    }
  };
  addLabelled(contact.phones, ContactField::Phone);
  addLabelled(contact.emails, ContactField::Email);
  // The address: one line per street line, then "City, Region", the postcode and the country.
  bool first = true;
  const auto addAddress = [&](const char* text, const size_t size) {
    if (size == 0) return;
    addLine(out, ContactField::Address, 0, text, size, !first);
    first = false;
  };
  const char* street = contact.street.c_str();
  const char* end = street + contact.street.size();
  while (street < end) {
    const char* newline = static_cast<const char*>(memchr(street, '\n', static_cast<size_t>(end - street)));
    const char* stop = newline ? newline : end;
    addAddress(street, static_cast<size_t>(stop - street));
    street = stop + 1;
  }
  PString town = contact.city;
  if (!contact.region.empty()) {
    if (!town.empty()) town += ", ";
    town += contact.region;
  }
  addAddress(town.c_str(), town.size());
  addAddress(contact.postcode.c_str(), contact.postcode.size());
  addAddress(contact.country.c_str(), contact.country.size());
  addDate(out, ContactField::Birthday, contact.birthday, order, names);
  addDate(out, ContactField::Anniversary, contact.anniversary, order, names);
  for (uint8_t i = 0; i < 4; ++i) {
    if (!contact.custom[i].empty()) {
      addLine(out, ContactField::Custom, i, contact.custom[i].c_str(), contact.custom[i].size());
    }
  }
}

uint16_t pageStarts(const int16_t* heights, const size_t count, const int16_t firstHeight, const int16_t height,
                    uint16_t* starts) {
  uint16_t pages = 1;
  starts[0] = 0;
  int16_t room = firstHeight;
  for (size_t i = 0; i < count; ++i) {
    // A new page, unless this block is the page's first.
    if (heights[i] > room && starts[pages - 1] != i) {
      starts[pages++] = static_cast<uint16_t>(i);
      room = height;
    }
    room = static_cast<int16_t>(room - heights[i]);
  }
  return pages;
}

bool parseContactDate(const char* text, const size_t length, const DateOrder order, const uint32_t today,
                      uint32_t& date) {
  // Numbers split as parseTypedDate() splits them.
  const int yearNumber = order == DateOrder::YearMonthDay ? 1 : 3;  // which number is the year
  int numbers = 0;
  int yearLength = 0;
  bool inNumber = false;
  for (size_t i = 0; i < length; ++i) {
    const bool digit = text[i] >= '0' && text[i] <= '9';
    if (digit && !inNumber) ++numbers;
    if (digit && numbers == yearNumber) ++yearLength;
    inNumber = digit;
  }
  if (numbers == 2) {
    // Checked in a leap year from its first day, so 29 February is a date.
    if (!parseTypedDate(text, length, order, 20000101, date)) return false;
    date %= 10000;  // no year
    return true;
  }
  if (yearLength <= 2 && today == 0) return false;  // no clock: the century is unknown
  if (!parseTypedDate(text, length, order, today, date)) return false;
  if (yearLength <= 2 && date / 10000 > today / 10000) date -= 1000000;  // a later year: 19xx
  return true;
}

}  // namespace pim::ui
