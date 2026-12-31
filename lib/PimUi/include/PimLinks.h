#pragma once

// Linked items on record views (spec pim-item-screens "Linked items are on
// the view, never in a menu", "Attaching an existing note").
#include <PimStore.h>

namespace pim::ui {

// The role an item is named by, from most to least specific: task, event,
// contact, note. 0 for an item with no role.
uint8_t mainRole(uint8_t roles);

struct LinkedItem {
  RecordId id{};
  uint8_t role = 0;  // mainRole() of the item
};

// The items attached to `id` or that it is attached to, trashed ones left
// out (and the item itself, should sync link it to itself), grouped by main role (task, event, contact, note) and then
// by title. Subtasks and tags are not "linked items": they are shown on their own.
PVector<LinkedItem> linkedItems(const PimStore& store, const RecordId& id);

// Whether `id` has an attached link (not tags or subtasks), as the list rows
// mark it.
bool hasAttachedLinks(const PimStore& store, const RecordId& id);

// A note's attachments (pim-projects D7), in the store's link order:
// `visit` gets the name shown (the title, or the file name field when the
// title is empty; may be empty) and the size in bytes (0 if the size field
// is missing or not 8 bytes with the top bit clear). Each file's card is read
// for its fields. The device holds no bytes in v1.
using AttachmentVisit = void (*)(void* context, const RecordId& id, const PString& name, uint64_t size);
void forEachAttachment(PimStore& store, const RecordId& note, AttachmentVisit visit, void* context);
// "512 B", "300 KB", "1.2 MB" or "2.5 GB" (1 KB = 1024 B).
void formatFileSize(uint64_t bytes, char* out, size_t size);

// Items that can be linked to `id`: with one of `roles` (0: any role), not
// trashed, not a file, not `id` itself and not already linked to it; for a
// project `id`, not a project or already a member either. Most recently
// changed first, at most `limit`. A done
// task is left out unless another of its roles is wanted. With
// `leaveOutLinked` false only `id` itself is left out (Share, Add to).
PVector<RecordId> linkableItems(const PimStore& store, const RecordId& id, uint8_t roles, size_t limit,
                                bool leaveOutLinked = true);

// The link search screen: the hits of `query` with one of `roles` (0: any)
// that can be linked to `id`, by the same rules, in the store's search order,
// at most `limit`. Done tasks are kept: the user asked for them by name.
PVector<RecordId> linkableMatches(PimStore& store, const RecordId& id, const PString& query, uint8_t roles,
                                  size_t limit, bool leaveOutLinked = true);

// Modify link, Remove link (spec "Removing a link"): removes every attached
// link between `a` and `b`, either way; both items are kept. False if none
// was found or one could not be removed.
bool unlinkItems(PimStore& store, const RecordId& a, const RecordId& b);

}  // namespace pim::ui
