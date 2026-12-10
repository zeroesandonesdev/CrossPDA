#pragma once

// The Contacts list (pim-apps-ui design D29): the display name kept as the
// title (core-data-model D4), the order by last name, then first name, and
// the letter strip. The contact view's lines and pages (design D30).
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

#include "PimDateFormat.h"

namespace pim::ui {

// "First Last", or whichever of them exists, or else the company; false
// (and `out` empty) if all three are empty.
bool contactTitle(const Item& contact, PString& out);

// By last name, then first name, ignoring ASCII case; a contact whose title
// doesn't end in " " + last name sorts by its whole title.
bool contactBefore(const ItemSummary& a, const ItemSummary& b);
// The contacts in `notebook` and below (all if zero), in that order;
// trashed ones left out.
PVector<RecordId> sortedContacts(const PimStore& store, const RecordId& notebook);

// The list row's name: "Smith, Bob" (the title if it has no last name
// after a first name).
void contactListName(const ItemSummary& contact, PString& out);
// 'A'-'Z' for the sort key's first letter (ASCII, upper case); '#' else.
char contactLetter(const ItemSummary& contact);

// The letter strip: 13 pairs, A-B to Y-Z.
constexpr uint8_t kLetterPairs = 13;
// The first index in `letters` (one per sorted contact) whose letter is in
// the pair, or `letters.size()` if none.
size_t firstInPair(const PVector<char>& letters, uint8_t pair);

// "Acme Ltd · Engineer": the company (unless it is the title) and the job
// title; empty if neither.
void contactSubtitle(const Item& contact, PString& out);

// One line of the contact view: a field with a value, in Palm's order.
enum class ContactField : uint8_t { Phone, Email, Address, Birthday, Anniversary, Custom };
struct ContactLine {
  ContactField field = ContactField::Phone;
  uint8_t label = 0;       // the phone or email label, or the custom field (0-3)
  uint8_t index = 0;       // which phone or email
  bool continued = false;  // a further address line: no label
  PString text;
};
// Phones, emails, the address (street lines, "City, Region", postcode,
// country), birthday, anniversary, custom fields 1-4.
void contactLines(const Item& contact, DateOrder order, const DateNames& names, PVector<ContactLine>& out);

// A birthday or anniversary typed as for parseTypedDate(), except that
// without a year it is kept without one (year 0000), and a two-digit year
// is the latest year not after this one ("80" is 1980; refused if `today`
// is 0). False if it isn't a real date.
bool parseContactDate(const char* text, size_t length, DateOrder order, uint32_t today, uint32_t& date);

// Splits blocks of the given heights into pages: the first page has
// `firstHeight`, the others `height`. A block goes whole to the next page
// if it doesn't fit; one taller than a page has a page of its own. `starts`
// (room for `count` + 1) gets each page's first block; returns the page
// count (at least 1).
uint16_t pageStarts(const int16_t* heights, size_t count, int16_t firstHeight, int16_t height, uint16_t* starts);

}  // namespace pim::ui
