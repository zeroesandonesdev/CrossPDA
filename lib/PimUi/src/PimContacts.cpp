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

int compareIgnoringCase(const PString& a, const PString& b) {
  return compareParts(Part{a.c_str(), a.size()}, Part{b.c_str(), b.size()});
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

bool showsCompany(const PString& name, const PString& company) { return !company.empty() && company != name; }

namespace {
// U+00C0-U+017F (Latin-1 Supplement and Latin Extended-A) folded to the
// index letter: À-Å Æ to A, Ç to C, Ð to D, Ø Œ to O, Þ to T, ß ſ to S,
// Ł to L and so on; '#' for × and ÷. 192 bytes in flash.
constexpr char kLatinFold[] =
    "AAAAAAACEEEEIIIIDNOOOOO#OUUUUYTSAAAAAAACEEEEIIIIDNOOOOO#OUUUUYTY"
    "AAAAAACCCCCCCCDDDDEEEEEEEEEEGGGGGGGGHHHHIIIIIIIIIIIIJJKKKLLLLLLLLL"
    "LNNNNNNNNNOOOOOOOORRRRRRSSSSSSSSTTTTTTUUUUUUUUUUUUWWYYYZZZZZZS";
static_assert(sizeof(kLatinFold) == 0x180 - 0xC0 + 1, "one letter per code point");
}  // namespace

char contactLetter(const ItemSummary& contact) {
  const size_t at = std::min<size_t>(contact.lastNameAt, contact.title.size());
  if (at >= contact.title.size()) return '#';
  const auto first = static_cast<uint8_t>(contact.title[at]);
  if (first >= 0xC3 && first <= 0xC5 && at + 1 < contact.title.size()) {  // a two-byte U+00C0-U+017F
    const auto next = static_cast<uint8_t>(contact.title[at + 1]);
    if ((next & 0xC0) == 0x80) return kLatinFold[(((first & 0x1F) << 6) | (next & 0x3F)) - 0xC0];
  }
  const char c = upper(static_cast<char>(first));
  return c >= 'A' && c <= 'Z' ? c : '#';
}

uint8_t contactGroupOf(const char letter) {
  return letter >= 'A' && letter <= 'X' ? static_cast<uint8_t>((letter - 'A') / 2) : kLastGroup;
}

void contactGroupLabel(const uint8_t group, char* out) {
  out[0] = static_cast<char>('A' + std::min(group, kLastGroup) * 2);
  out[1] = static_cast<char>(out[0] + 1);
  out[2] = group >= kLastGroup ? '#' : '\0';
  out[3] = '\0';
}

uint8_t contactGroupLetters(const uint8_t group, char* out) {
  out[0] = static_cast<char>('A' + std::min(group, kLastGroup) * 2);
  out[1] = static_cast<char>(out[0] + 1);
  if (group < kLastGroup) return 2;
  out[2] = '#';
  return 3;
}

bool contactListed(const char letter, const uint8_t group, const char only) {
  if (group == kAllGroups) return true;
  if (only != '\0') return letter == only;
  return contactGroupOf(letter) == group;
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

void contactLines(const Item& contact, const DateOrder order, const DateNames& names, PVector<ContactLine>& out,
                  const bool labelled) {
  out.clear();
  if (labelled) {
    if (!contact.company.empty() && contact.company != contact.title) {
      addLine(out, ContactField::Company, 0, contact.company.c_str(), contact.company.size());
    }
    if (!contact.jobTitle.empty()) {
      addLine(out, ContactField::JobTitle, 0, contact.jobTitle.c_str(), contact.jobTitle.size());
    }
  }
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
  if (!labelled) addAddress(contact.postcode.c_str(), contact.postcode.size());
  addAddress(contact.country.c_str(), contact.country.size());
  if (labelled && !contact.postcode.empty()) {
    addLine(out, ContactField::Postcode, 0, contact.postcode.c_str(), contact.postcode.size());
  }
  addDate(out, ContactField::Birthday, contact.birthday, order, names);
  addDate(out, ContactField::Anniversary, contact.anniversary, order, names);
  for (uint8_t i = 0; i < 4; ++i) {
    if (!contact.custom[i].empty()) {
      addLine(out, ContactField::Custom, i, contact.custom[i].c_str(), contact.custom[i].size());
    }
  }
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
