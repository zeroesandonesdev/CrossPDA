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

// Items that can be linked to `id`: with one of `roles` (0: any role), not
// trashed, not `id` itself and not already linked to it, most recently changed
// first, at most `limit`. A done task is left out unless another of its roles
// is wanted.
PVector<RecordId> linkableItems(const PimStore& store, const RecordId& id, uint8_t roles, size_t limit);

// The link search screen: the hits of `query` with one of `roles` (0: any)
// that can be linked to `id`, by the same rules, in the store's search order,
// at most `limit`. Done tasks are kept: the user asked for them by name.
PVector<RecordId> linkableMatches(PimStore& store, const RecordId& id, const PString& query, uint8_t roles,
                                  size_t limit);

// The Link picker's actions (spec "The Link picker suits the open record";
// events mirror tasks, owner 2026-12-10; design D32).
enum class LinkAction : uint8_t {
  MakeTask,       // adds the task role to the open record
  Schedule,       // adds the event role
  AttachToTask,   // attaches the open record to a chosen task
  AttachToEvent,  // ... to a chosen event
  LinkContact,    // "Link a contact" (a note)
  AddContact,     // "Add a contact" (a task or event)
  AddSubtask,
  AttachNote,      // an existing note
  NewNoteForIt,    // a new note attached to it
  NewNoteAbout,    // a contact's: "New note about Bob"
  NewTaskFor,      // "New task for Bob"
  NewMeetingWith,  // "New meeting with Bob"
  LinkExisting,    // any item
};
constexpr size_t kMaxLinkActions = 5;
// The actions for a record open in the view of `view` (one role) whose roles
// are `roles`; roles it already has are not offered, nor any role if it
// `repeats` (the task and event roles share the rule but not its start; owner
// 2026-12-10). Returns the count.
size_t linkActions(uint8_t view, uint8_t roles, bool repeats, LinkAction (&out)[kMaxLinkActions]);

}  // namespace pim::ui
