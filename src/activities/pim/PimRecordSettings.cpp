// Details shared by the record views (design D33): the shared lines, Also a,
// the notebook, and the task and event settings any view can show.
#if CROSSPDA_PIM
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimCategories.h>
#include <PimClipboard.h>
#include <PimEventEdit.h>
#include <PimEventTime.h>
#include <PimNoteEdit.h>
#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "NotebookPickerScreen.h"
#include "PimEditorActivity.h"
#include "PimNavigation.h"
#include "PimRecordScreen.h"
#include "PimRowText.h"
#include "PimService.h"

namespace {

constexpr size_t kCategoryMax = 40;  // bytes typed for a new category
constexpr size_t kLocationMax = 80;  // bytes typed for a location
constexpr uint8_t kRoles[] = {pim::kRoleNote, pim::kRoleTask, pim::kRoleEvent, pim::kRoleContact};

using pim_rows::clock24h;

uint32_t today() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  return PIM_SERVICE.localNow(date, seconds) ? date : 0;
}

// What removing `role` takes away (spec "Unticking asks first").
const char* removeMessage(const uint8_t role) {
  switch (role) {
    case pim::kRoleTask:
      return tr(STR_PIM_REMOVE_TASK_ROLE);
    case pim::kRoleEvent:
      return tr(STR_PIM_REMOVE_EVENT_ROLE);
    case pim::kRoleContact:
      return tr(STR_PIM_REMOVE_CONTACT_ROLE);
    default:
      return tr(STR_PIM_REMOVE_NOTE_ROLE);
  }
}

}  // namespace

void PimRecordScreen::showDetails(const uint8_t view, const DetailsEntry* own, size_t count) {
  if (!PIM_SERVICE.isOpen() || !found) return;
  const pim::PimStore& store = PIM_SERVICE.store();
  const pim::ItemSummary* self = store.summary(item);
  if (!self) return;
  // Room for the fixed lines added below: Link, Notebook, Also a, up to three
  // other roles' settings, Private and Copy.
  constexpr size_t kFixedLines = 8;
  count = std::min(count, kMaxDetails - kFixedLines);
  // A missing notebook means the default one (record format, tag 6).
  const pim::Notebook* book = store.notebook(self->notebook);
  if (!book) book = store.notebook(store.defaultNotebook());
  pim::PString notebookLabel = tr(STR_PIM_NOTEBOOK);  // whole, so no character is cut
  notebookLabel += ": ";
  if (book) notebookLabel += book->name;
  const char* options[kMaxDetails];
  uint8_t parts[kMaxDetails];
  size_t shown = 0;
  const auto add = [&](const char* label, const uint8_t part) {
    options[shown] = label;
    parts[shown++] = part;
  };
  for (size_t i = 0; i < count; ++i) add(own[i].label, own[i].part);
  add(tr(STR_PIM_LINK), kLinkPart);
  add(notebookLabel.c_str(), kNotebookPart);
  add(tr(STR_PIM_ALSO_A), kRolesPart);
  // A line for each other role with settings (owner 2026-12-10); a note has none.
  if (view != pim::kRoleTask && (self->roles & pim::kRoleTask)) add(tr(STR_PIM_TASK_SETTINGS), kTaskSettings);
  if (view != pim::kRoleEvent && (self->roles & pim::kRoleEvent)) add(tr(STR_PIM_EVENT_SETTINGS), kEventSettings);
  if (view != pim::kRoleContact && (self->roles & pim::kRoleContact)) {
    add(tr(STR_PIM_CONTACT_SETTINGS), kContactSettings);
  }
  // Spec pim-item-screens: Private, ticked like Also a's roles.
  char privateLabel[32];
  snprintf(privateLabel, sizeof(privateLabel), self->is(pim::ItemSummary::kPrivate) ? "[x] %s" : "[  ] %s",
           tr(STR_PIM_PRIVATE));
  add(privateLabel, kPrivatePart);
  add(tr(STR_PIM_COPY), kCopyPart);
  std::vector<uint8_t> chosen(parts, parts + shown);
  showOptions(tr(STR_DETAILS), options, static_cast<int>(shown), 0,
              [this, view, chosen = std::move(chosen)](const int choice) {
                if (choice >= 0 && static_cast<size_t>(choice) < chosen.size()) runPart(view, chosen[choice]);
              });
}

size_t PimRecordScreen::addRoleSettings(const uint8_t role, DetailsEntry* out) const {
  size_t count = 0;
  switch (role) {
    case pim::kRoleTask: {
      const bool topLevel = PIM_SERVICE.isOpen() && pim::isZeroId(PIM_SERVICE.store().parentOf(item));
      out[count++] = {tr(STR_PIM_DUE_DATE), kTaskPart + static_cast<uint8_t>(TaskPart::DueDate)};
      out[count++] = {tr(STR_PIM_PRIORITY), kTaskPart + static_cast<uint8_t>(TaskPart::Priority)};
      out[count++] = {tr(STR_PIM_REPEAT), kTaskPart + static_cast<uint8_t>(TaskPart::Repeat)};
      if (topLevel) out[count++] = {tr(STR_PIM_CATEGORY), kTaskPart + static_cast<uint8_t>(TaskPart::Category)};
      break;
    }
    case pim::kRoleEvent:
      out[count++] = {tr(STR_PIM_DATE), kEventPart + static_cast<uint8_t>(EventPart::Date)};
      out[count++] = {tr(STR_PIM_TIME), kEventPart + static_cast<uint8_t>(EventPart::Time)};
      out[count++] = {tr(STR_PIM_REPEAT), kEventPart + static_cast<uint8_t>(EventPart::Repeat)};
      out[count++] = {tr(STR_PIM_LOCATION), kEventPart + static_cast<uint8_t>(EventPart::Location)};
      break;
    case pim::kRoleContact:
      for (uint8_t i = 0; i <= static_cast<uint8_t>(ContactPart::CustomLabels); ++i) {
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
    showLinkPicker(view);
  } else if (part == kNotebookPart) {
    pickNotebook();
  } else if (part == kRolesPart) {
    editRoles(view);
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
  }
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

// The notebook picker screen (owner 2026-12-10), picking for this record.
void PimRecordScreen::pickNotebook() {
  if (!PIM_SERVICE.isOpen()) return;
  // Shared with the picker, which writes the choice before it closes.
  auto choice = std::make_shared<pim::RecordId>();
  app.clearTapFlash();
  startActivityForResult(std::make_unique<NotebookPickerScreen>(renderer, mappedInput, appSlot(), choice, notebook),
                         [this, choice](const ActivityResult&) {
                           if (pim::isZeroId(*choice) || *choice == notebook) return;
                           const pim::RecordId to = *choice;
                           // The notebook belongs to the whole item, so a series is not asked which dates.
                           saveItem([to](pim::Item& record) {
                             record.notebook = to;
                             return true;
                           });
                         });
}

void PimRecordScreen::editRoles(const uint8_t view) {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::ItemSummary* self = PIM_SERVICE.store().summary(item);
  if (!self) return;
  char labels[std::size(kRoles)][48];
  const char* options[std::size(kRoles)];
  for (size_t i = 0; i < std::size(kRoles); ++i) {
    snprintf(labels[i], sizeof(labels[i]), (self->roles & kRoles[i]) ? "[x] %s" : "[  ] %s",
             PimRecordScreen::roleLabel(kRoles[i]));
    options[i] = labels[i];
  }
  showOptions(tr(STR_PIM_ALSO_A), options, static_cast<int>(std::size(kRoles)), 0, [this, view](const int choice) {
    if (choice >= 0 && static_cast<size_t>(choice) < std::size(kRoles)) toggleRole(view, kRoles[choice]);
  });
}

void PimRecordScreen::toggleRole(const uint8_t view, const uint8_t role) {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::ItemSummary* self = PIM_SERVICE.store().summary(item);
  if (!self) return;
  const uint8_t roles = self->roles;
  if (!(roles & role)) {
    // As in the Link picker (design D32): a repeating item gains no task or event role.
    if ((role == pim::kRoleTask || role == pim::kRoleEvent) && self->is(pim::ItemSummary::kRepeats)) {
      showMessage(tr(STR_PIM_ALSO_A), tr(STR_PIM_REPEATS_KEEP_ROLES));
      return;
    }
    if (role == pim::kRoleTask) {
      runLinkAction(pim::ui::LinkAction::MakeTask);
    } else if (role == pim::kRoleEvent) {
      runLinkAction(pim::ui::LinkAction::Schedule);  // asks the date and time
    } else {
      saveItem([role](pim::Item& record) {
        pim::addRole(record, static_cast<pim::Role>(role));
        return true;
      });
    }
    return;
  }
  if (roles == role) {
    showMessage(tr(STR_PIM_ALSO_A), tr(STR_PIM_NEEDS_A_ROLE));
    return;
  }
  char title[48];
  snprintf(title, sizeof(title), tr(STR_PIM_REMOVE_ROLE_FORMAT), PimRecordScreen::roleLabel(role));
  confirmAction(title, removeMessage(role), tr(STR_PIM_REMOVE), [this, view, role] {
    saveItem([role](pim::Item& record) {
      // A repeating task left without its event counts from the event's start.
      if (role == pim::kRoleEvent && record.has(pim::kRoleTask) && !record.repeatRule.empty() && !record.dueDate &&
          record.startDate != 0) {
        record.dueDate = record.startDate;
      }
      pim::removeRole(record, static_cast<pim::Role>(role));
      return true;
    });
    // This view's role is gone: show the item in the view of its main role.
    if (role == view && PIM_SERVICE.isOpen()) {
      const pim::ItemSummary* now = PIM_SERVICE.store().summary(item);
      if (now && !(now->roles & role)) {
        app.clearTapFlash();
        PimNavigation::replaceItem(renderer, mappedInput, viewOf(pim::ui::mainRole(now->roles)), appSlot(), item);
      }
    }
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
  pim::Item task;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, task)) return;
  switch (part) {
    case TaskPart::DueDate:
    case TaskPart::Category:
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
      pickRepeat(pim::ui::repeatChoiceOf(task.repeatRule, due), [this](const pim::ui::RepeatChoice picked) {
        const uint32_t now = today();
        saveItem([picked, now](pim::Item& record) { return pim::ui::setRepeat(record, picked, now); });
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
  const char* options[] = {tr(STR_PIM_TODAY), tr(STR_PIM_TOMORROW), tr(STR_PIM_IN_A_WEEK), tr(STR_PIM_OTHER_DATE),
                           tr(STR_PIM_NO_DUE_DATE)};
  showOptions(tr(STR_PIM_DUE_DATE), options, canClear ? 5 : 4, 0, [this, due](const int choice) {
    if (choice == 3) {
      typeDueDate(due != 0 ? due : today());
      return;
    }
    static constexpr pim::ui::QuickDue kQuick[] = {pim::ui::QuickDue::Today, pim::ui::QuickDue::Tomorrow,
                                                   pim::ui::QuickDue::InAWeek, pim::ui::QuickDue::None,
                                                   pim::ui::QuickDue::None};
    if (choice < 0 || choice > 4) return;
    const uint32_t date = pim::ui::quickDueDate(kQuick[choice], today());
    if (choice != 4 && date == 0) return;  // today is unknown
    saveItem([date](pim::Item& record) {
      if (date == 0) {
        if (!record.repeatRule.empty()) return false;
        record.dueDate.reset();
      } else {
        record.dueDate = date;
        pim::ui::restartRepeat(record, today());
      }
      return true;
    });
  });
}

void PimRecordScreen::typeDueDate(const uint32_t shown) {
  typeDate(tr(STR_PIM_DUE_DATE), shown, [this](const uint32_t date) {
    saveItem([date](pim::Item& record) {
      record.dueDate = date;
      pim::ui::restartRepeat(record, today());
      return true;
    });
  });
}

// Spec "Task categories": the existing ones, New category..., No category.
void PimRecordScreen::editCategory() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::PimStore& store = PIM_SERVICE.store();
  pim::PVector<pim::RecordId> tags = pim::ui::categories(store);
  if (tags.size() > pim::ui::kMaxCategoriesShown) {
    LOG_INF("PIM", "%u categories not listed", static_cast<unsigned>(tags.size() - pim::ui::kMaxCategoriesShown));
    tags.resize(pim::ui::kMaxCategoriesShown);
  }
  const pim::RecordId current = pim::ui::categoryOf(store, item);
  // Short-lived: the popup copies the labels.
  std::vector<const char*> options;
  options.reserve(tags.size() + 2);
  int shown = static_cast<int>(tags.size()) + 1;  // No category
  for (const pim::RecordId& tag : tags) {
    if (tag == current) shown = static_cast<int>(options.size());
    options.push_back(store.tag(tag)->name.c_str());
  }
  options.push_back(tr(STR_PIM_NEW_CATEGORY));
  options.push_back(tr(STR_PIM_NO_CATEGORY));
  showOptions(tr(STR_PIM_CATEGORY), options.data(), static_cast<int>(options.size()), shown,
              [this, tags = std::move(tags)](const int choice) {
                if (choice < 0) return;
                const auto index = static_cast<size_t>(choice);
                if (index == tags.size()) {
                  typeCategory();
                  return;
                }
                if (index > tags.size() + 1 || !PIM_SERVICE.isOpen()) return;
                pim::PimStore& store = PIM_SERVICE.store();
                const pim::Tag* tag = index < tags.size() ? store.tag(tags[index]) : nullptr;
                if (index < tags.size() && !tag) return;  // gone meanwhile
                if (!pim::ui::setCategory(store, item, tag ? tag->name : pim::PString())) {
                  LOG_ERR("PIM", "Category not set");
                }
                reload();
              });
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
    if (!pim::ui::setCategory(PIM_SERVICE.store(), item, name)) LOG_ERR("PIM", "Category not set");
    reload();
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
    case EventPart::Date: {
      // Today, Tomorrow, In a week or a typed date; the event keeps how many days it spans.
      // Dates are in the event's own zone, which the title names.
      const char* options[] = {tr(STR_PIM_TODAY), tr(STR_PIM_TOMORROW), tr(STR_PIM_IN_A_WEEK), tr(STR_PIM_OTHER_DATE)};
      char title[64];
      const char* zone = eventZoneShown();
      snprintf(title, sizeof(title), zone != nullptr ? "%s  %s" : "%s", tr(STR_PIM_DATE), zone);
      showOptions(title, options, 4, 0, [this, zone](const int choice) {
        if (choice == 3) {
          char typed[64];
          snprintf(typed, sizeof(typed), zone != nullptr ? "%s  %s" : "%s", tr(STR_PIM_DATE), zone);
          typeDate(typed, eventDate(), [this](const uint32_t date) { moveEventTo(date); });
          return;
        }
        static constexpr pim::ui::QuickDue kQuick[] = {pim::ui::QuickDue::Today, pim::ui::QuickDue::Tomorrow,
                                                       pim::ui::QuickDue::InAWeek};
        if (choice < 0 || choice > 2) return;
        const uint32_t date = pim::ui::quickDueDate(kQuick[choice], eventToday());
        if (date != 0) moveEventTo(date);  // 0: today is unknown
      });
      return;
    }
    case EventPart::Time:
      editEventTime();
      return;
    case EventPart::Location:
      editLocation();
      return;
    case EventPart::Repeat: {
      pim::Item event;
      if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, event)) return;
      pickRepeat(pim::ui::eventRepeat(event), [this](const pim::ui::RepeatChoice picked) {
        const uint32_t now = today();
        // Repeat always changes the series.
        saveItem([picked, now](pim::Item& record) {
          if (!pim::ui::setEventRepeat(record, picked)) return false;
          // Also a task: count it from today, as the task view does.
          if (record.roles & pim::kRoleTask) pim::ui::restartRepeat(record, now);
          return true;
        });
      });
      return;
    }
  }
}

// All day, the start (keeping the length) or the end, each with the
// hour-then-minutes picker.
void PimRecordScreen::editEventTime() {
  pim::Item event;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, event)) return;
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
  const char* options[] = {tr(STR_PIM_ALL_DAY), startLabel, endLabel};
  // Times are edited in the event's own zone, which the title names.
  char title[64];
  const char* zone = eventZoneShown();
  snprintf(title, sizeof(title), zone != nullptr ? "%s  %s" : "%s", tr(STR_PIM_TIME), zone);
  showOptions(title, options, timed ? 3 : 2, timed ? 1 : 0, [this, timed, startTime, endTime](const int choice) {
    if (choice == 0) {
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
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    std::string text = std::get<KeyboardResult>(result.data).text;
    saveShown([text = std::move(text)](pim::Item& record) {
      // Empty clears it.
      if (!pim::ui::titleFromTyping(text.c_str(), text.size(), record.location)) record.location.clear();
      return true;
    });
  });
}

#endif  // CROSSPDA_PIM
