#include "PimContacts.h"

#include <algorithm>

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

}  // namespace pim::ui
