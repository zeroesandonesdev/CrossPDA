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
// -1, 0 or 1: `a` against `b` ignoring ASCII case, as contactBefore() compares names.
int compareIgnoringCase(const PString& a, const PString& b);
// The contacts in `notebook` and below (all if zero), in that order;
// trashed ones left out.
PVector<RecordId> sortedContacts(const PimStore& store, const RecordId& notebook);

// The list row's name: "Smith, Bob" (the title if it has no last name
// after a first name).
void contactListName(const ItemSummary& contact, PString& out);
// Whether a contact row shows `company` beside `name`: not when it is empty
// or the same as the name.
bool showsCompany(const PString& name, const PString& company);
// 'A'-'Z' for the sort key's first letter, upper case; an accented Latin
// letter folds into its own ("Étienne" is E, "Øvre" O, "ßauer" S; owner
// 2026-12-15); '#' for anything else (digits, symbols, other scripts).
char contactLetter(const ItemSummary& contact);

// The index down the list's right edge (design D40, owner 2026-12-15): 13
// cells, A-B to W-X, then "YZ#" for Y, Z and names starting with a digit
// or symbol.
constexpr uint8_t kLetterGroups = 13;
constexpr uint8_t kLastGroup = 12;    // "YZ#"
constexpr uint8_t kAllGroups = 0xFF;  // no group chosen
// The group of a contactLetter().
uint8_t contactGroupOf(char letter);
// "AB" ... "WX", or "YZ#"; `out` has room for 4.
void contactGroupLabel(uint8_t group, char* out);
// The letters a chosen group splits into: 'A' and 'B', or 'Y', 'Z' and '#'.
// Returns how many (up to 3) were written to `out`.
uint8_t contactGroupLetters(uint8_t group, char* out);
// Whether a contact with `letter` is listed: every contact with no group,
// the group's otherwise, and only `only` once a letter is chosen ('\0': none).
bool contactListed(char letter, uint8_t group, char only);

// "Acme Ltd · Engineer": the company (unless it is the title) and the job
// title; empty if neither.
void contactSubtitle(const Item& contact, PString& out);

// One line of the contact view: a field with a value, in Palm's order.
enum class ContactField : uint8_t { Phone, Email, Address, Birthday, Anniversary, Custom, Company, JobTitle, Postcode };
struct ContactLine {
  ContactField field = ContactField::Phone;
  uint8_t label = 0;       // the phone or email label, or the custom field (0-3)
  uint8_t index = 0;       // which phone or email
  bool continued = false;  // a further address line: no label
  PString text;
};
// Phones, emails, the address (street lines, "City, Region", postcode,
// country), birthday, anniversary, custom fields 1-4. `labelled` (the view,
// design D40): the company (unless it is the title) and job title first, and
// the postcode on a line of its own after the address.
void contactLines(const Item& contact, DateOrder order, const DateNames& names, PVector<ContactLine>& out,
                  bool labelled = false);

// A birthday or anniversary typed as for parseTypedDate(), except that
// without a year it is kept without one (year 0000), and a two-digit year
// is the latest year not after this one ("80" is 1980; refused if `today`
// is 0). False if it isn't a real date.
bool parseContactDate(const char* text, size_t length, DateOrder order, uint32_t today, uint32_t& date);

}  // namespace pim::ui
