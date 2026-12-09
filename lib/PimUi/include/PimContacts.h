#pragma once

// The Contacts list (pim-apps-ui design D29): the display name kept as the
// title (core-data-model D4), the order by last name, then first name, and
// the letter strip.
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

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

}  // namespace pim::ui
