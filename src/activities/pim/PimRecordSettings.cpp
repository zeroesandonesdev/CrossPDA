// Details shared by the record views (design D33, D40): the shared lines,
// Move, categories, and the task and event settings any view can show.
#if CROSSPDA_PIM
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimCategories.h>
#include <PimClipboard.h>
#include <PimEventEdit.h>
#include <PimEventTime.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>
#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "CategoryScreen.h"
#include "CrossPointSettings.h"
#include "NotebookPickerScreen.h"
#include "PimEditorActivity.h"
#include "PimNavigation.h"
#include "PimRecordScreen.h"
#include "PimRowText.h"
#include "PimService.h"
#include "PimTransfer.h"

namespace {

constexpr size_t kCategoryMax = 40;  // bytes typed for a new category
constexpr size_t kLocationMax = 80;      // bytes typed for a location
constexpr size_t kNotebookNameMax = 60;  // bytes typed for a new notebook

using pim_rows::clock24h;

uint32_t today() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  return PIM_SERVICE.localNow(date, seconds) ? date : 0;
}

}  // namespace

void PimRecordScreen::showDetails(const uint8_t view, const DetailsEntry* own, size_t count) {
  if (!PIM_SERVICE.isOpen() || !found) return;
  const pim::PimStore& store = PIM_SERVICE.store();
  const pim::ItemSummary* self = store.summary(item);
  if (!self) return;
  // Room for the fixed lines added below: Move, Category, Link, Projects,
  // up to three other roles' settings, Private, Copy and Export.
  constexpr size_t kFixedLines = 10;
  count = std::min(count, kMaxDetails - kFixedLines);
  const char* options[kMaxDetails];
  uint8_t parts[kMaxDetails];
  size_t shown = 0;
  const auto add = [&](const char* label, const uint8_t part) {
    options[shown] = label;
    parts[shown++] = part;
  };
  for (size_t i = 0; i < count; ++i) add(own[i].label, own[i].part);
  // Design D40, owner 2026-12-15: Move in every app, a Category line for
  // notes and contacts (tasks and events have theirs among their own lines);
  // "Also a" is gone.
  // A project is in no notebook and has members, not links (pim-projects D11);
  // nor is a task, or a task and event (tasks-without-notebooks D1).
  const bool project = view == pim::kRoleProject;
  if (pim::inNotebook(self->roles)) add(tr(STR_PIM_MOVE), kMovePart);
  if (view == pim::kRoleNote || view == pim::kRoleContact || project) add(tr(STR_PIM_CATEGORY), kCategoryPart);
  if (!project) add(tr(STR_PIM_LINK), kLinkPart);
  if (!project) add(tr(STR_PIM_PROJECTS), kProjectsPart);
  // A line for each other role with settings (owner 2026-12-10), for items
  // made with several roles before D40 or by sync; a note has none. Only an
  // event can also be a task (tasks-without-notebooks D2).
  if (view == pim::kRoleEvent && (self->roles & pim::kRoleTask)) add(tr(STR_PIM_TASK_SETTINGS), kTaskSettings);
  if (view != pim::kRoleEvent && (self->roles & pim::kRoleEvent)) add(tr(STR_PIM_EVENT_SETTINGS), kEventSettings);
  if (view != pim::kRoleContact && (self->roles & pim::kRoleContact)) {
    add(tr(STR_PIM_CONTACT_SETTINGS), kContactSettings);
  }
  // Spec pim-item-screens: Private, ticked.
  char privateLabel[32];
  snprintf(privateLabel, sizeof(privateLabel), self->is(pim::ItemSummary::kPrivate) ? "[x] %s" : "[  ] %s",
           tr(STR_PIM_PRIVATE));
  add(privateLabel, kPrivatePart);
  add(tr(STR_PIM_COPY), kCopyPart);
  if (view == pim::kRoleNote) add(tr(STR_PIM_EXPORT), kExportPart);
  std::vector<uint8_t> chosen(parts, parts + shown);
  showOptions(tr(STR_DETAILS), options, static_cast<int>(shown), 0,
              [this, view, chosen = std::move(chosen)](const int choice) {
                if (choice >= 0 && static_cast<size_t>(choice) < chosen.size()) runPart(view, chosen[choice]);
              });
}

size_t PimRecordScreen::addRoleSettings(const uint8_t role, DetailsEntry* out, const bool taskView) const {
  size_t count = 0;
  switch (role) {
    case pim::kRoleTask: {
      const bool topLevel = PIM_SERVICE.isOpen() && pim::isZeroId(PIM_SERVICE.store().parentOf(item));
      out[count++] = {tr(STR_PIM_DUE_DATE), kTaskPart + static_cast<uint8_t>(TaskPart::DueDate)};
      if (taskView) {
        out[count++] = {tr(STR_PIM_EVENT_TIME), kTaskPart + static_cast<uint8_t>(TaskPart::EventTime)};
        const pim::ItemSummary* self = PIM_SERVICE.isOpen() ? PIM_SERVICE.store().summary(item) : nullptr;
        if (self != nullptr && self->has(pim::kRoleEvent)) {
          out[count++] = {tr(STR_PIM_REMOVE_EVENT_TIME), kTaskPart + static_cast<uint8_t>(TaskPart::RemoveEventTime)};
        }
      }
      out[count++] = {tr(STR_PIM_PRIORITY), kTaskPart + static_cast<uint8_t>(TaskPart::Priority)};
      out[count++] = {tr(STR_PIM_REPEAT), kTaskPart + static_cast<uint8_t>(TaskPart::Repeat)};
      // Owner 2026-12-15: Skip lives here, offered while a date is missed.
      const uint32_t now = today();
      if (PIM_SERVICE.isOpen() && now != 0 && PIM_SERVICE.store().taskDue(item, now).missed != 0) {
        out[count++] = {tr(STR_PIM_SKIP_MISSED), kTaskPart + static_cast<uint8_t>(TaskPart::SkipMissed)};
      }
      if (topLevel) out[count++] = {tr(STR_PIM_CATEGORY), kTaskPart + static_cast<uint8_t>(TaskPart::Category)};
      break;
    }
    case pim::kRoleEvent:
      out[count++] = {tr(STR_PIM_EVENT_TIME), kEventPart + static_cast<uint8_t>(EventPart::EventTime)};
      out[count++] = {tr(STR_PIM_REPEAT), kEventPart + static_cast<uint8_t>(EventPart::Repeat)};
      out[count++] = {tr(STR_PIM_LOCATION), kEventPart + static_cast<uint8_t>(EventPart::Location)};
      out[count++] = {tr(STR_PIM_CATEGORY), kEventPart + static_cast<uint8_t>(EventPart::Category)};
      break;
    case pim::kRoleContact:
      for (uint8_t i = 0; i <= static_cast<uint8_t>(ContactPart::Custom); ++i) {
        out[count++] = {contactPartLabel(static_cast<ContactPart>(i)), static_cast<uint8_t>(kContactPart + i)};
      }
      break;
    default:
      break;
  }
  return count;
}

void PimRecordScreen::showRoleSettings(const uint8_t role) {
  DetailsEntry entries[kMaxDetails];
  const size_t count = addRoleSettings(role, entries);
  const char* options[kMaxDetails];
  uint8_t parts[kMaxDetails];
  for (size_t i = 0; i < count; ++i) {
    options[i] = entries[i].label;
    parts[i] = entries[i].part;
  }
  const char* title = role == pim::kRoleTask    ? tr(STR_PIM_TASK_SETTINGS)
                      : role == pim::kRoleEvent ? tr(STR_PIM_EVENT_SETTINGS)
                                                : tr(STR_PIM_CONTACT_SETTINGS);
  std::vector<uint8_t> chosen(parts, parts + count);
  showOptions(title, options, static_cast<int>(count), 0, [this, chosen = std::move(chosen)](const int choice) {
    // Only role parts here, which don't use the view.
    if (choice >= 0 && static_cast<size_t>(choice) < chosen.size()) runPart(0, chosen[choice]);
  });
}

void PimRecordScreen::runPart(const uint8_t view, const uint8_t part) {
  if (part < kRolePart) {
    editPart(part);
  } else if (part < kEventPart) {
    editTaskPart(static_cast<TaskPart>(part - kTaskPart));
  } else if (part < kContactPart) {
    editEventPart(static_cast<EventPart>(part - kEventPart));
  } else if (part < kLinkPart) {
    editContactPart(static_cast<ContactPart>(part - kContactPart));
  } else if (part == kLinkPart) {
    showLink();
  } else if (part == kMovePart) {
    showMove();
  } else if (part == kCategoryPart) {
    editCategory();
  } else if (part == kTaskSettings) {
    showRoleSettings(pim::kRoleTask);
  } else if (part == kEventSettings) {
    showRoleSettings(pim::kRoleEvent);
  } else if (part == kContactSettings) {
    showRoleSettings(pim::kRoleContact);
  } else if (part == kPrivatePart) {
    togglePrivateItem();
  } else if (part == kCopyPart) {
    copyText(view);
  } else if (part == kExportPart) {
    exportNote();
  } else if (part == kProjectsPart) {
    pickProjects();
  }
}

// Only from an open note view, which shows the note, so a private one is
// exported only while it is shown.
void PimRecordScreen::exportNote() {
  showOptions(tr(STR_PIM_EXPORT), pim_transfer::kFormatLabels, pim_transfer::kFormatCount, 0, [this](const int choice) {
    if (choice < 0 || choice >= pim_transfer::kFormatCount) return;
    char report[200];
    pim_transfer::runExport(renderer, pim_transfer::ExportScope::Note, item, static_cast<pim::ui::ExportFormat>(choice),
                            report, sizeof(report));
    if (report[0] != '\0') showMessage(tr(STR_PIM_EXPORT), report);
  });
}

// Only from an open view, which shows the item, so a private one is copied
// only while it is shown.
void PimRecordScreen::copyText(const uint8_t view) {
  pim::Item record;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, record) || record.trashedAt) return;
  pim::PString text;
  if (view == pim::kRoleContact) {
    pim::PString subtitle;
    pim::ui::contactSubtitle(record, subtitle);
    pim::PVector<pim::ui::ContactLine> lines;
    pim::ui::contactLines(record, PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames, lines);
    pim::PString custom[4];
    customLabelTexts(custom);
    std::vector<const char*> labels;
    labels.reserve(lines.size());
    for (const pim::ui::ContactLine& line : lines) labels.push_back(contactLineLabel(line, custom));
    pim::ui::contactCopyText(record.title, subtitle, lines, labels.data(), record.body, text);
  } else {
    pim::ui::itemCopyText(record.title, record.body, text);
  }
  PIM_SERVICE.setClipboard(text.data(), text.size());
  showMessage(tr(STR_PIM_COPY), tr(STR_DONE));
}

// Private belongs to the whole item, so a series is not asked which dates;
// its changed occurrences follow it (PimStore::privateItem). Made private
// while private records are hidden, it stays open here but leaves every list.
void PimRecordScreen::togglePrivateItem() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::ItemSummary* self = PIM_SERVICE.store().summary(item);
  if (!self) return;
  const bool makePrivate = !self->is(pim::ItemSummary::kPrivate);
  saveItem([makePrivate](pim::Item& record) {
    record.isPrivate = makePrivate;
    return true;
  });
}

// Move (design D40, every app since owner 2026-12-15): Move to notebook (the
// notebook picker screen, picking for this item) or New notebook.
void PimRecordScreen::showMove() {
  const char* options[] = {tr(STR_PIM_MOVE_TO_NOTEBOOK), tr(STR_PIM_NEW_NOTEBOOK)};
  showOptions(tr(STR_PIM_MOVE), options, 2, 0, [this](const int choice) {
    if (choice == 0) pickNotebook();
    if (choice == 1) newNotebookForItem();
  });
}

void PimRecordScreen::pickNotebook() {
  if (!PIM_SERVICE.isOpen()) return;
  // Shared with the picker, which writes the choice before it closes.
  auto choice = std::make_shared<pim::RecordId>();
  app.clearTapFlash();
  startActivityForResult(std::make_unique<NotebookPickerScreen>(renderer, mappedInput, appSlot(), choice, notebook),
                         [this, choice](const ActivityResult&) {
                           if (pim::isZeroId(*choice) || *choice == notebook) return;
                           moveToNotebook(*choice);
                         });
}

// Spec "Moving a note to a new notebook": the name, then the notebook of
// that name (a new top-level one if none has it), then the item moved into
// it. A new notebook is deleted again if the move fails.
void PimRecordScreen::newNotebookForItem() {
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_NEW_NOTEBOOK), "",
                                                       PimEditorActivity::Mode::Title, kNotebookNameMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: notebook keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::PString name;
    if (!pim::ui::titleFromTyping(text.c_str(), text.size(), name)) return;  // nothing typed
    pim::PimStore& store = PIM_SERVICE.store();
    pim::RecordId to = pim::ui::notebookNamed(store, name);
    const bool made = pim::isZeroId(to);
    if (made && !store.createNotebook(name, pim::RecordId{}, to)) {
      LOG_ERR("PIM", "Notebook not created: %u", static_cast<unsigned>(store.lastError()));
      showMessage(tr(STR_PIM_NEW_NOTEBOOK), tr(STR_PIM_NOT_SAVED));
      return;
    }
    pim::Item record;
    bool moved = store.getItem(item, record) && !record.trashedAt;
    if (moved) {
      record.notebook = to;
      moved = store.saveItem(record);
    }
    if (!moved) {
      LOG_ERR("PIM", "Not moved: %u", static_cast<unsigned>(store.lastError()));
      if (made && !store.deleteNotebook(to)) LOG_ERR("PIM", "Empty notebook left");
      showMessage(tr(STR_PIM_NEW_NOTEBOOK), tr(STR_PIM_NOT_SAVED));
    }
    reload();
  });
}

void PimRecordScreen::moveToNotebook(const pim::RecordId& to) {
  // The notebook belongs to the whole item, so a series is not asked which dates.
  saveItem([to](pim::Item& record) {
    record.notebook = to;
    return true;
  });
}

// ---- Task settings ----

void PimRecordScreen::editTaskPart(const TaskPart part) {
  if (part == TaskPart::DueDate) {
    editDueDate();
    return;
  }
  if (part == TaskPart::Category) {
    editCategory();
    return;
  }
  if (part == TaskPart::EventTime) {
    editEventTime();
    return;
  }
  if (part == TaskPart::RemoveEventTime) {
    removeTaskTime();
    return;
  }
  // A task with a time repeats from its event start (D3), as the Calendar
  // shows it.
  if (part == TaskPart::Repeat && PIM_SERVICE.isOpen()) {
    const pim::ItemSummary* self = PIM_SERVICE.store().summary(item);
    if (self != nullptr && self->has(pim::kRoleEvent)) {
      editEventPart(EventPart::Repeat);
      return;
    }
  }
  if (part == TaskPart::SkipMissed) {
    // The missed date is passed over without being done (spec "Skipping").
    const uint32_t now = today();
    if (!PIM_SERVICE.isOpen() || now == 0) return;
    if (!PIM_SERVICE.store().handleTaskOccurrence(item, now, false)) LOG_ERR("PIM", "Occurrence not skipped");
    reload();
    return;
  }
  pim::Item task;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, task)) return;
  switch (part) {
    case TaskPart::DueDate:
    case TaskPart::Category:
    case TaskPart::SkipMissed:
    case TaskPart::EventTime:
    case TaskPart::RemoveEventTime:
      return;
    case TaskPart::Priority: {
      char labels[5][32];
      const char* options[5];
      for (int i = 0; i < 5; ++i) {
        snprintf(labels[i], sizeof(labels[i]), tr(STR_PIM_PRIORITY_FORMAT), static_cast<unsigned>(i + 1));
        options[i] = labels[i];
      }
      showOptions(tr(STR_PIM_PRIORITY), options, 5, std::max(0, task.priority - 1), [this](const int choice) {
        if (choice < 0 || choice > 4) return;
        saveItem([choice](pim::Item& record) {
          record.priority = static_cast<uint8_t>(choice + 1);
          return true;
        });
      });
      return;
    }
    case TaskPart::Repeat: {
      const uint32_t due = task.dueDate ? *task.dueDate : 0;
      pickRepeat(pim::ui::repeatChoiceOf(task.repeatRule, due), pim::ui::repeatWeekdays(task.repeatRule, due),
                 due != 0 ? due : today(), [this](const pim::ui::RepeatChoice picked, const uint8_t days) {
                   const uint32_t now = today();
                   saveItem([picked, days, now](pim::Item& record) {
                     return picked == pim::ui::RepeatChoice::Weekdays ? pim::ui::setRepeatWeekdays(record, days, now)
                                                                       : pim::ui::setRepeat(record, picked, now);
                   });
                 });
      return;
    }
  }
}

void PimRecordScreen::editDueDate() {
  pim::Item task;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, task)) return;
  const uint32_t due = task.dueDate ? *task.dueDate : 0;
  // A repeating task counts from its due date, so it can't lose it.
  const bool canClear = pim::ui::repeatChoiceOf(task.repeatRule, due) == pim::ui::RepeatChoice::None;
  // The picker opens at the date the view shows: Next for a repeating task, else today.
  const uint32_t now = today();
  uint32_t shown = due;
  if (!task.repeatRule.empty() && now != 0) {
    const uint32_t next = PIM_SERVICE.store().taskDue(item, now).next;
    if (next != 0) shown = next;
  }
  if (shown == 0) shown = now;
  pickQuickDate(tr(STR_PIM_DUE_DATE), shown, canClear ? tr(STR_PIM_NO_DUE_DATE) : nullptr, [this](const uint32_t date) {
    saveItem([date](pim::Item& record) {
      if (date == 0) {
        if (!record.repeatRule.empty()) return false;
        record.dueDate.reset();
      } else {
        record.dueDate = date;
        // A task with a time repeats from its event start, not the due date.
        if (!record.has(pim::kRoleEvent)) pim::ui::restartRepeat(record, today());
      }
      return true;
    });
  });
}

// The owner's list (design D40): Week today is the same weekday next week;
// Other date... opens the date picker.
void PimRecordScreen::pickQuickDate(const char* title, const uint32_t shown, const char* noneLabel,
                                    std::function<void(uint32_t)> onDate) {
  const char* options[] = {tr(STR_PIM_TODAY), tr(STR_PIM_TOMORROW), tr(STR_PIM_WEEK_TODAY), tr(STR_PIM_OTHER_DATE),
                           noneLabel};
  showOptions(title, options, noneLabel != nullptr ? 5 : 4, 0,
              [this, title, shown, onDate = std::move(onDate)](const int choice) {
                if (choice == 3) {
                  pickDate(title, shown, onDate);
                  return;
                }
                static constexpr pim::ui::QuickDue kQuick[] = {pim::ui::QuickDue::Today, pim::ui::QuickDue::Tomorrow,
                                                               pim::ui::QuickDue::InAWeek, pim::ui::QuickDue::None,
                                                               pim::ui::QuickDue::None};
                if (choice < 0 || choice > 4) return;
                const uint32_t date = pim::ui::quickDueDate(kQuick[choice], today());
                if (choice != 4 && date == 0) return;  // today is unknown
                onDate(date);
              });
}

// Spec "Categories in every app" (owner review 2026-12-14): New category,
// Existing category (the Category screen) and No category. A task's
// subtasks follow it (design D40).
void PimRecordScreen::editCategory() {
  if (!PIM_SERVICE.isOpen()) return;
  const bool has = !pim::isZeroId(pim::ui::categoryOf(PIM_SERVICE.store(), item));
  const char* options[] = {tr(STR_PIM_NEW_CATEGORY), tr(STR_PIM_EXISTING_CATEGORY), tr(STR_PIM_NO_CATEGORY)};
  showOptions(tr(STR_PIM_CATEGORY), options, 3, has ? 1 : 2, [this](const int choice) {
    switch (choice) {
      case 0:
        typeCategory();
        return;
      case 1:
        chooseCategory();
        return;
      case 2:
        setItemCategory(pim::PString());
        return;
      default:
        return;
    }
  });
}

void PimRecordScreen::chooseCategory() {
  auto chosen = std::make_shared<pim::RecordId>();
  auto screen = makeUniqueNoThrow<CategoryScreen>(renderer, mappedInput, appSlot(), chosen);
  if (!screen) {
    LOG_ERR("PIM", "OOM: category screen");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(screen), [this, chosen](const ActivityResult&) {
    if (pim::isZeroId(*chosen) || !PIM_SERVICE.isOpen()) return;
    const pim::Tag* tag = PIM_SERVICE.store().tag(*chosen);
    if (tag) setItemCategory(tag->name);  // a copy: setting it can change the store's tags
  });
}

void PimRecordScreen::setItemCategory(const pim::PString name) {
  if (!PIM_SERVICE.isOpen()) return;
  if (!pim::ui::setCategoryWithSubtasks(PIM_SERVICE.store(), item, name)) LOG_ERR("PIM", "Category not set");
  reload();
}

void PimRecordScreen::typeCategory() {
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_NEW_CATEGORY), "",
                                                       PimEditorActivity::Mode::Title, kCategoryMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: category keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::PString name;
    if (!pim::ui::titleFromTyping(text.c_str(), text.size(), name)) return;  // nothing typed
    setItemCategory(name);
  });
}

// ---- Event settings ----

uint32_t PimRecordScreen::eventDate() const {
  pim::Item event;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, event)) return 0;
  return event.startDate;
}

const char* PimRecordScreen::eventZoneShown() const {
  pim::Item event;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, event)) return nullptr;
  const pim::PimStore& store = PIM_SERVICE.store();
  const pim_time::DeviceLocalTime device;
  const pim::ui::EventTimes times(device, &pim_time::tableRule);
  pim::ui::ShownTimes shown;
  if (!pim::ui::eventInDeviceTime(store, event, eventDate(), times, shown)) return nullptr;
  const pim::ItemSummary* summary = store.summary(item);
  return summary != nullptr ? pim_time::eventZoneName(store, *summary) : nullptr;
}

uint32_t PimRecordScreen::eventToday() const {
  const uint32_t device = today();
  if (device == 0 || !PIM_SERVICE.isOpen()) return device;
  const pim::PimStore& store = PIM_SERVICE.store();
  const pim::ItemSummary* summary = store.summary(item);
  if (summary == nullptr || summary->zone == 0 || summary->is(pim::ItemSummary::kAllDay)) return device;
  const pim_time::DeviceLocalTime local;
  const pim::ui::EventTimes times(local, &pim_time::tableRule);
  const pim::ui::PosixZone* zone = times.zone(store, summary->zone);
  if (zone == nullptr) return device;
  uint32_t date = 0;
  uint16_t minute = 0;
  pim::ui::ZoneTime(*zone).split(PIM_SERVICE.nowMs(), date, minute);
  return date;
}

void PimRecordScreen::eventDayLabel(const uint32_t date, char* out, const size_t size) const {
  char day[pim::ui::kDateTextSize];
  pim::ui::formatDate(day, sizeof(day), date, pim::ui::DateStyle::Short, PIM_SERVICE.settings().appearance.dateOrder,
                      pim::ui::kEnglishDateNames);
  const char* zone = eventZoneShown();
  snprintf(out, size, zone != nullptr ? "%s  %s" : "%s", day, zone);
}

void PimRecordScreen::moveEventTo(const uint32_t date) {
  const uint32_t from = eventDate();
  if (from != 0 && date != from) moveWholeEvent(from, date);
}

void PimRecordScreen::moveWholeEvent(const uint32_t from, const uint32_t date) {
  pim::Item event;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, event)) return;
  if (event.repeatRule.empty()) {
    const int32_t days = pim::dayNumber(date) - pim::dayNumber(from);
    saveItem([days](pim::Item& record) {
      pim::ui::setEventDate(record, pim::addDays(record.startDate, days));
      return true;
    });
    return;
  }
  // Daily and weekly by days, monthly and yearly onto the new day.
  const pim::ui::SeriesShift step = pim::ui::seriesShift(event, from, date);
  saveItem([step](pim::Item& series) {
    pim::ui::moveSeries(series, step);
    return true;
  });
  const auto move = [step](const uint32_t original) { return pim::ui::shiftDate(original, step); };
  if (PIM_SERVICE.isOpen() && !PIM_SERVICE.store().shiftOccurrences(item, move)) {
    LOG_ERR("PIM", "Changed occurrences not moved");
  }
}

void PimRecordScreen::editEventPart(const EventPart part) {
  switch (part) {
    case EventPart::EventTime:
      editEventTime();
      return;
    case EventPart::Location:
      editLocation();
      return;
    case EventPart::Category:
      editCategory();
      return;
    case EventPart::Repeat: {
      pim::Item event;
      if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, event)) return;
      pickRepeat(pim::ui::eventRepeat(event), pim::ui::repeatWeekdays(event.repeatRule, event.startDate),
                 event.startDate, [this](const pim::ui::RepeatChoice picked, const uint8_t days) {
                   const uint32_t now = today();
                   // Repeat always changes the series.
                   saveItem([picked, days, now](pim::Item& record) {
                     const bool set = picked == pim::ui::RepeatChoice::Weekdays
                                          ? pim::ui::setEventRepeatWeekdays(record, days)
                                          : pim::ui::setEventRepeat(record, picked);
                     if (!set) return false;
                     // Also a task: count it from today, as the task view does.
                     if (record.roles & pim::kRoleTask) pim::ui::restartRepeat(record, now);
                     return true;
                   });
                 });
      return;
    }
  }
}

// Spec "Event view layout": the date (the date picker; the event keeps how
// many days it spans), All day, the start (keeping the length) or the end,
// each time with the hour-then-minutes picker. Dates and times are in the
// event's own zone, which the title names.
void PimRecordScreen::editEventTime(uint32_t newDate) {
  pim::Item event;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, event)) return;
  // A task with no time yet (tasks-without-notebooks D3): All day or Starts
  // at on the due date, so a repeating task keeps its anchor; today without
  // one, the date picker without a clock.
  if (!event.has(pim::kRoleEvent) && newDate == 0) {
    newDate = event.dueDate ? *event.dueDate : today();
    if (newDate == 0) {
      pickDate(tr(STR_PIM_DATE), 0, [this](const uint32_t date) { editEventTime(date); });
      return;
    }
  }
  const bool timed = !event.allDay && event.startTime.has_value();
  const uint16_t startTime = timed ? *event.startTime : 0;
  const uint16_t endTime = timed ? (event.endTime ? *event.endTime : startTime) : 0;
  char start[pim::ui::kDateTextSize] = "";
  char end[pim::ui::kDateTextSize] = "";
  char startLabel[pim::ui::kDateTextSize + 16];
  char endLabel[pim::ui::kDateTextSize + 16];
  if (timed) {
    pim::ui::formatTime(start, sizeof(start), startTime, clock24h(), pim::ui::kEnglishDateNames);
    pim::ui::formatTime(end, sizeof(end), endTime, clock24h(), pim::ui::kEnglishDateNames);
  } else {
    snprintf(start, sizeof(start), "-");
  }
  snprintf(startLabel, sizeof(startLabel), tr(STR_PIM_START_FORMAT), start);
  snprintf(endLabel, sizeof(endLabel), tr(STR_PIM_END_FORMAT), end);
  char day[pim::ui::kDateTextSize];
  pim::ui::formatDate(day, sizeof(day), eventDate(), pim::ui::DateStyle::Short,
                      PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames);
  char dateLabel[pim::ui::kDateTextSize + 16];
  snprintf(dateLabel, sizeof(dateLabel), tr(STR_PIM_DATE_LINE_FORMAT), day);
  const char* options[] = {dateLabel, tr(STR_PIM_ALL_DAY), startLabel, endLabel};
  const int skip = newDate != 0 ? 1 : 0;  // no time yet: no Date or End line, no zone
  char title[64];
  const char* zone = skip != 0 ? nullptr : eventZoneShown();
  snprintf(title, sizeof(title), zone != nullptr ? "%s  %s" : "%s", tr(STR_PIM_EVENT_TIME), zone);
  showOptions(title, options + skip, timed ? 4 : 3 - skip, 0, [this, timed, startTime, endTime, newDate](int pick) {
    pick += newDate != 0 ? 1 : 0;
    if (pick == 0) {
      char pickerTitle[64];
      const char* shownZone = eventZoneShown();
      snprintf(pickerTitle, sizeof(pickerTitle), shownZone != nullptr ? "%s  %s" : "%s", tr(STR_PIM_DATE), shownZone);
      pickDate(pickerTitle, eventDate(), [this](const uint32_t date) { moveEventTo(date); });
      return;
    }
    const int choice = pick - 1;
    if (newDate != 0 && choice == 0) {
      saveItem([newDate](pim::Item& record) {
        pim::ui::startAllDayEvent(record, newDate);
        return true;
      });
    } else if (newDate != 0 && choice == 1) {
      const auto from = static_cast<uint16_t>(PIM_SERVICE.settings().calendar.dayStartHour * 60);
      pickTime(tr(STR_PIM_STARTS_AT), from, [this, newDate](const uint16_t at) {
        saveItem([newDate, at](pim::Item& record) {
          pim::ui::startEvent(record, newDate, at);
          return true;
        });
      });
    } else if (choice == 0) {
      saveShown([](pim::Item& record) {
        pim::ui::setAllDay(record);
        return true;
      });
    } else if (choice == 1) {
      const auto from = static_cast<uint16_t>(timed ? startTime : PIM_SERVICE.settings().calendar.dayStartHour * 60);
      pickTime(tr(STR_PIM_STARTS_AT), from, [this](const uint16_t at) {
        saveShown([at](pim::Item& record) {
          pim::ui::setEventStart(record, at);
          return true;
        });
      });
    } else if (choice == 2) {
      pickTime(tr(STR_PIM_ENDS_AT), endTime, [this](const uint16_t at) {
        saveShown([this, at](pim::Item& record) {
          if (pim::ui::setEventEnd(record, at)) return true;
          showMessage(tr(STR_PIM_TIME), tr(STR_PIM_END_AFTER_START));
          return false;
        });
      });
    }
  });
}

// After a confirmation: the alarms and location go with the time.
void PimRecordScreen::removeTaskTime() {
  confirmAction(tr(STR_PIM_REMOVE_EVENT_TIME), tr(STR_PIM_REMOVE_TIME_CONFIRM), tr(STR_PIM_REMOVE), [this] {
    saveItem([](pim::Item& record) {
      if (!record.has(pim::kRoleEvent)) return false;
      pim::ui::removeEventTime(record);
      return true;
    });
  });
}

void PimRecordScreen::editLocation() {
  pim::Item event;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, event)) return;
  std::string start(event.location.c_str(), event.location.size());
  const size_t limit = std::max(kLocationMax, start.size());
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_LOCATION), std::move(start),
                                                       PimEditorActivity::Mode::Title, limit);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: location keyboard");
    return;
  }
  keyboard->editsItem(item, recordPrivate());
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, opened = event.location](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::PString typed;  // empty clears it
    pim::ui::titleFromTyping(text.c_str(), text.size(), typed);
    // A location a sync changed meanwhile is kept (pim::ui::typedFieldSave).
    saveShown([this, opened, typed](pim::Item& record) {
      switch (pim::ui::typedFieldSave(record.location, opened, typed)) {
        case pim::ui::FieldSave::Same:
          return false;
        case pim::ui::FieldSave::ChangedElsewhere:
          showMessage(tr(STR_PIM_LOCATION), tr(STR_PIM_FIELD_CHANGED_NOT_SAVED));
          return false;
        case pim::ui::FieldSave::Write:
          break;
      }
      record.location = typed;
      return true;
    });
  });
}

#endif  // CROSSPDA_PIM
