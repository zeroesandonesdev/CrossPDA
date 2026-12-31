#if CROSSPDA_PIM

#include "ProjectViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimContacts.h>
#include <PimLinks.h>
#include <PimNoteEdit.h>
#include <PimTrash.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>

#include "PimDeviceTime.h"
#include "PimEditorActivity.h"
#include "PimLauncherIcons.h"
#include "PimListIcons.h"
#include "PimListScreen.h"  // kPimLinkMark
#include "PimNavigation.h"
#include "PimRowText.h"
#include "PimService.h"
#include "ProjectText.h"
#include "fontIds.h"

namespace fui = freeink::ui;
using pim::ui::kProjectGroupCount;
using pim::ui::OverviewPage;
using pim::ui::ProjectGroup;

namespace {

constexpr int16_t kHeadingHeight = pim::ui::kMinTouchSize;
constexpr int16_t kIconSize = 20;
constexpr size_t kDescriptionLines = 3;  // more ends in "..."; the editor shows all
constexpr int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif

// The role each group's rows open as.
constexpr uint8_t kGroupRoles[kProjectGroupCount] = {pim::kRoleTask, pim::kRoleEvent, pim::kRoleNote,
                                                     pim::kRoleContact};
// Each group's mark (D18): its heading's icon, and its rows' but a task's,
// whose mark is its tick box. Contacts use the app's icon at half size.
const freeink::Icon* const kGroupIcons[kProjectGroupCount] = {&icon_pim_task_open_20, &icon_pim_event_20,
                                                              &icon_pim_note_20, &icon_pim_contacts_40};
// What Remove from project says is kept, by group.
const StrId kKept[kProjectGroupCount] = {StrId::STR_PIM_PROJECT_KEPT_TASK, StrId::STR_PIM_PROJECT_KEPT_EVENT,
                                         StrId::STR_PIM_PROJECT_KEPT_NOTE, StrId::STR_PIM_PROJECT_KEPT_CONTACT};

const char* groupName(const size_t group) {
  switch (static_cast<ProjectGroup>(group)) {
    case ProjectGroup::OpenTasks:
      return tr(STR_PIM_TASKS);
    case ProjectGroup::Events:
      return tr(STR_PIM_EVENTS);
    case ProjectGroup::Notes:
      return tr(STR_PIM_NOTES);
    case ProjectGroup::Contacts:
      break;
  }
  return tr(STR_PIM_CONTACTS);
}

// Whether (group, row) comes before the page start `end` (no group: the end).
bool before(const size_t group, const size_t row, const OverviewPage& end) {
  if (end.group == kProjectGroupCount) return true;
  return group < end.group || (group == end.group && row < end.row);
}

// An event row's detail: its date and time, or "Earlier".
void eventDetail(const pim::ui::ProjectRow& row, char* out, const size_t size) {
  out[0] = '\0';
  const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
  if (row.earlier) {
    snprintf(out, size, "%s", tr(STR_PIM_EARLIER));
    return;
  }
  if (row.date == 0) return;
  const size_t n =
      pim::ui::formatDate(out, size, row.date, pim::ui::DateStyle::DayMonth, order, pim::ui::kEnglishDateNames);
  if (row.time == pim::ItemSummary::kNoTime || n + 2 >= size) return;
  out[n] = ' ';
  pim::ui::formatTime(out + n + 1, size - n - 1, row.time, pim_rows::clock24h(), pim::ui::kEnglishDateNames);
}

}  // namespace

ProjectViewScreen::ProjectViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                     const pim::RecordId& project, const pim::ui::AppSlot app)
    : PimRecordScreen("PimProjectView", renderer, mappedInput, app, project) {}

void ProjectViewScreen::onEnterScreen() {
  app.on(kRowAction, &ProjectViewScreen::onRowEvent, this);
  app.on(kFieldAction, &ProjectViewScreen::onFieldEvent, this);
  app.on(kTickAction, &ProjectViewScreen::onTickEvent, this);
  registerPages();  // the page Back returns to; a marker or link opening the project gets page 1
  load();
}

void ProjectViewScreen::load() {
  pim::Item card;
  const bool ok =
      PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, card) && card.has(pim::kRoleProject) && !card.trashedAt;
  char text[kLines][kValueSize] = {};
  pim::PVector<Row> loaded;
  pim::PVector<TaskRowView> loadedTasks;
  size_t starts[kProjectGroupCount + 1] = {};
  if (ok) {
    startDate = card.projectStart.value_or(0);
    targetDate = card.projectTarget.value_or(0);
    project_text::dateText(startDate, tr(STR_PIM_PROJECT_NO_DATE), text[kStartPart], kValueSize);
    project_text::dateText(targetDate, tr(STR_PIM_PROJECT_NO_DATE), text[kTargetPart], kValueSize);
    // The groups are read here, on opening and after each change, never per draw.
    const pim::PimStore& store = PIM_SERVICE.store();
    const pim_time::DeviceLocalTime device;
    const pim::ui::EventTimes times(device, &pim_time::tableRule);
    const uint32_t day = todayOrZero();
    const pim::PVector<pim::RecordId> members = pim::ui::projectMembers(store, item);
    pim::ui::ProjectGroups groups;
    pim::ui::projectGroups(store, times, members, day, groups);
    // groups.rows[0] (open member tasks) is not drawn: the Tasks section is `tasks`, below.
    size_t total = 0;
    for (size_t g = 1; g < kProjectGroupCount; ++g) total += groups.rows[g].size();
    loaded.reserve(total);
    // The open tasks are drawn from `tasks`, below.
    for (size_t g = 1; g < kProjectGroupCount; ++g) {
      starts[g] = loaded.size();
      for (const pim::ui::ProjectRow& member : groups.rows[g]) {
        const pim::ItemSummary* summary = store.summary(member.id);
        if (summary == nullptr) continue;
        Row row;
        row.id = member.id;
        row.date = member.date;
        row.title = summary->title;
        if (static_cast<ProjectGroup>(g) == ProjectGroup::Events) eventDetail(member, row.detail, sizeof(row.detail));
        // As the Notes and Contacts lists: a note's link mark, a contact's list name.
        if (static_cast<ProjectGroup>(g) == ProjectGroup::Notes)
          row.linked = pim::ui::hasAttachedLinks(store, member.id);
        if (static_cast<ProjectGroup>(g) == ProjectGroup::Contacts) pim::ui::contactListName(*summary, row.title);
        loaded.push_back(std::move(row));
      }
    }
    starts[kProjectGroupCount] = loaded.size();
    // The Tasks section: projectMembers()' open tasks, with their subtasks (D17).
    const pim::PVector<pim::ui::TaskRow> open =
        pim::ui::memberTaskRows(store, members, pim::ui::TaskShow::Open, pim::ui::TaskSort::DueDate, day);
    const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
    loadedTasks.reserve(open.size());
    for (const pim::ui::TaskRow& task : open) {
      TaskRowView view;
      if (fillTaskRow(store, task, order, view)) loadedTasks.push_back(std::move(view));
    }
  }
  {
    RenderLock lock;
    found = ok;
    name.swap(card.title);
    description.swap(card.body);
    memcpy(values, text, sizeof(values));
    rows.swap(loaded);
    tasks.swap(loadedTasks);
    memcpy(groupStart, starts, sizeof(groupStart));
    drawn = false;
  }
  app.clearTapFlash();  // the pressed index would mark a row of the new list
  requestUpdate();
}

// ---- Record bar ----

// Link, New (D18): Note, Task, Event or Contact, each joining the project
// without asking for a notebook (D11).
void ProjectViewScreen::newLinked() {
  // As Link, New on the other views, with New contact added.
  const char* options[] = {tr(STR_PIM_NEW_NOTE), tr(STR_PIM_NEW_TASK), tr(STR_PIM_NEW_EVENT), tr(STR_PIM_NEW_CONTACT)};
  showOptions(tr(STR_PIM_NEW), options, 4, 0, [this](const int choice) {
    if (!PIM_SERVICE.isOpen()) return;
    const pim::RecordId inbox = PIM_SERVICE.store().defaultNotebook();
    constexpr NewLink kJoin = NewLink::JoinProject;
    switch (choice) {
      case 0:
        newNote(inbox, item, kJoin);
        return;
      case 1:
        // No notebook asked; the store files it in the default notebook until tasks-without-notebooks.
        newTask(pim::RecordId{}, pim::RecordId{}, item, kJoin);
        return;
      case 2: {
        const uint32_t date = todayOrZero();
        if (date != 0) {
          newAppointment(date, inbox, -1, item, kJoin);
        } else {
          // No clock: the day first, as Link, New does.
          pickDate(tr(STR_PIM_DATE), 0,
                   [this, inbox](const uint32_t day) { newAppointment(day, inbox, -1, item, kJoin); });
        }
        return;
      }
      case 3:
        newContact(inbox, [this](const pim::RecordId& id) {
          // The contact is kept either way; it opens only once it has joined.
          if (!PIM_SERVICE.store().addToProject(id, item)) {
            LOG_ERR("PIM", "Contact not added to the project");
            showMessage(tr(STR_PIM_PROJECT_ADD_ITEM), tr(STR_PIM_NOT_SAVED));
            return;
          }
          PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenContactView, appSlot(), id);
        });
        return;
      default:
        return;
    }
  });
}

// Link, Existing: the link search leaves out projects, files and members.
void ProjectViewScreen::linkHere(const pim::RecordId& chosen) { joinProject(chosen); }

void ProjectViewScreen::joinProject(const pim::RecordId& member) {
  if (!PIM_SERVICE.isOpen()) return;
  if (!PIM_SERVICE.store().addToProject(member, item)) {
    LOG_ERR("PIM", "Not added to the project: %u", static_cast<unsigned>(PIM_SERVICE.store().lastError()));
    showMessage(tr(STR_PIM_PROJECT_ADD_ITEM), tr(STR_PIM_NOT_SAVED));
  }
  load();
}

// D18: Title, Start date, Target date, Description, then Category, Private
// and Copy from the shared lines; no Move or Link.
void ProjectViewScreen::onDetails() {
  if (!found) return;
  const DetailsEntry own[] = {
      {tr(STR_PIM_TITLE), kTitlePart},
      {tr(STR_PIM_PROJECT_START_DATE), kStartPart},
      {tr(STR_PIM_PROJECT_TARGET_DATE), kTargetPart},
      {tr(STR_PIM_PROJECT_DESCRIPTION), kDescriptionPart},
  };
  showDetails(pim::kRoleProject, own, sizeof(own) / sizeof(own[0]));
}

void ProjectViewScreen::editPart(const uint8_t part) {
  switch (part) {
    case kTitlePart:
      editTitle(name);  // the loop task is the only writer of `name`
      return;
    case kStartPart:
    case kTargetPart: {
      // The choices of a task's Due date (D11).
      const bool target = part == kTargetPart;
      const uint32_t current = target ? targetDate : startDate;
      pickQuickDate(target ? tr(STR_PIM_PROJECT_TARGET_DATE) : tr(STR_PIM_PROJECT_START_DATE),
                    current != 0 ? current : todayOrZero(), tr(STR_PIM_PROJECT_NO_DATE),
                    [this, target](const uint32_t date) { saveDate(target, date); });
      return;
    }
    case kDescriptionPart:
      editDescription();
      return;
    default:
      return;
  }
}

void ProjectViewScreen::saveDate(const bool target, const uint32_t date) {
  saveItem([this, target, date](pim::Item& record) {
    std::optional<uint32_t>& field = target ? record.projectTarget : record.projectStart;
    if (field.value_or(0) == date) return false;
    const uint32_t start = target ? record.projectStart.value_or(0) : date;
    const uint32_t end = target ? date : record.projectTarget.value_or(0);
    if (start != 0 && end != 0 && end < start) {
      showMessage(tr(STR_DETAILS), tr(STR_PIM_PROJECT_TARGET_BEFORE_START));
      return false;
    }
    if (date == 0) {
      field.reset();
    } else {
      field = date;
    }
    return true;
  });
}

void ProjectViewScreen::editDescription() {
  // The loop task is the only writer of `description`.
  auto editor = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_PROJECT_DESCRIPTION),
                                                     std::string(description.c_str(), description.size()),
                                                     PimEditorActivity::Mode::Body);
  if (!editor) {
    LOG_ERR("PIM", "OOM: description editor");
    return;
  }
  editor->editsItem(item, recordPrivate());
  app.clearTapFlash();
  startActivityForResult(std::move(editor), [this, opened = description](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    const pim::PString typed(text.c_str(), text.size());
    // A description a sync changed meanwhile is kept (pim::ui::typedFieldSave).
    saveItem([this, &typed, &opened](pim::Item& record) {
      switch (pim::ui::typedFieldSave(record.body, opened, typed)) {
        case pim::ui::FieldSave::Same:
          return false;
        case pim::ui::FieldSave::ChangedElsewhere:
          showMessage(tr(STR_PIM_PROJECT_DESCRIPTION), tr(STR_PIM_FIELD_CHANGED_NOT_SAVED));
          return false;
        case pim::ui::FieldSave::Write:
          break;
      }
      record.body = typed;
      return true;
    });
  });
}

// D11: the members are kept, and leave the project only when it is deleted
// for good.
void ProjectViewScreen::deleteEffectSentence(char* out, const size_t size) const {
  out[0] = '\0';
  size_t counts[kProjectGroupCount];
  pim::ui::projectMemberCounts(PIM_SERVICE.store(), item, counts);
  if (counts[0] + counts[1] + counts[2] + counts[3] == 0) return;
  snprintf(out, size, tr(STR_PIM_PROJECT_DELETE_KEPT_FORMAT), static_cast<unsigned>(counts[0]),
           static_cast<unsigned>(counts[1]), static_cast<unsigned>(counts[2]), static_cast<unsigned>(counts[3]));
}

// ---- Pages ----

// D11, D18: past the first or last page, the previous or next project.
bool ProjectViewScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action != pim::ui::ButtonAction::Previous && action != pim::ui::ButtonAction::Next) return false;
  const int delta = action == pim::ui::ButtonAction::Next ? 1 : -1;
  // Not before the page is drawn: its page count may not be known yet.
  if (!turnPage(delta) && found && drawn) openNeighbour(delta);
  return true;
}

void ProjectViewScreen::openNeighbour(const int delta) {
  // Opened over Share, the history's top is another screen's.
  if (!PIM_SERVICE.isOpen() || isOpenedOver()) return;
  const pim::PVector<pim::RecordId> list = pim::ui::projectList(PIM_SERVICE.store());
  const auto at = std::find(list.begin(), list.end(), item);
  if (at == list.end()) return;
  const auto index = static_cast<std::ptrdiff_t>(at - list.begin()) + delta;
  if (index < 0 || index >= static_cast<std::ptrdiff_t>(list.size())) return;
  app.clearTapFlash();
  // In this view's place, so Back returns to where the projects were opened from.
  PimNavigation::replaceItem(renderer, mappedInput, PimNavigation::kScreenProjectView, appSlot(), list[index]);
}

// ---- Drawing ----

void ProjectViewScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ProjectViewScreen*>(user);
  if (!self->drawn || !self->found || event.value < 0) return;
  // The loop task is the only writer of the rows, so it reads without the lock.
  auto index = static_cast<size_t>(event.value);
  pim::RecordId id;
  size_t group = 0;   // ProjectGroup
  uint32_t date = 0;  // an event row's occurrence
  const bool taskRow = index < self->tasks.size();
  if (taskRow) {
    id = self->tasks[index].task.id;
  } else {
    index -= self->tasks.size();
    if (index >= self->rows.size()) return;
    while (group + 1 < kProjectGroupCount && index >= self->groupStart[group + 1]) ++group;
    id = self->rows[index].id;
    if (static_cast<ProjectGroup>(group) == ProjectGroup::Events) date = self->rows[index].date;
  }
  // Only the Tasks section lists non-members (members' subtasks), which can't be removed.
  const bool canRemove =
      event.longPress &&
      (!taskRow || (PIM_SERVICE.isOpen() && pim::ui::inProject(PIM_SERVICE.store(), id, self->item)));
  self->app.clearTapFlash();
  if (canRemove) {
    self->showRowMenu(id, group, date);
  } else {
    PimNavigation::openItem(self->renderer, self->mappedInput, viewOf(kGroupRoles[group]), self->appSlot(), id, date);
  }
}

// D11: a long press on a member offers Open and Remove from project, as
// Modify link does for links; Remove asks first and keeps the item.
void ProjectViewScreen::showRowMenu(const pim::RecordId& id, const size_t group, const uint32_t date) {
  const char* options[] = {tr(STR_OPEN), tr(STR_PIM_PROJECT_REMOVE)};
  showOptions(tr(STR_PIM_PROJECTS), options, 2, 0, [this, id, group, date](const int choice) {
    if (choice == 0) {
      PimNavigation::openItem(renderer, mappedInput, viewOf(kGroupRoles[group]), appSlot(), id, date);
      return;
    }
    const pim::ItemSummary* summary = PIM_SERVICE.isOpen() ? PIM_SERVICE.store().summary(id) : nullptr;
    if (choice != 1 || summary == nullptr) return;
    char title[48];
    char project[48];
    pim::ui::shortTitle(summary->title.empty() ? tr(STR_PIM_UNTITLED) : summary->title.c_str(), title, sizeof(title),
                        40);
    pim::ui::shortTitle(name.empty() ? tr(STR_PIM_UNTITLED) : name.c_str(), project, sizeof(project), 40);
    char message[200];
    snprintf(message, sizeof(message), tr(STR_PIM_PROJECT_REMOVE_FORMAT), title, project,
             I18n::getInstance().get(kKept[group]));
    confirmAction(tr(STR_PIM_PROJECT_REMOVE), message, tr(STR_PIM_REMOVE), [this, id] {
      if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().removeFromProject(id, item)) {
        LOG_ERR("PIM", "Not removed from the project");
        showMessage(tr(STR_PIM_PROJECT_REMOVE), tr(STR_PIM_NOT_SAVED));
      }
      load();
    });
  });
}

// A tapped line opens its choices at once, as on the other views (design
// D40).
void ProjectViewScreen::onFieldEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ProjectViewScreen*>(user);
  if (!self->drawn || !self->found || event.value < 0) return;
  self->app.clearTapFlash();
  self->editPart(static_cast<uint8_t>(event.value));
}

// The tick box ticks in place, as in the Tasks list; the rows are read again.
void ProjectViewScreen::onTickEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ProjectViewScreen*>(user);
  if (!self->drawn || !self->found || event.value < 0) return;
  const auto index = static_cast<size_t>(event.value);
  if (index >= self->tasks.size()) return;
  self->app.clearTapFlash();
  self->tickTask(self->tasks[index].task, [self] { self->load(); });
}

// An event, note or contact row (D18): its icon, the title, then on the
// right the detail (at most half the row) or a note's link mark.
void ProjectViewScreen::drawRow(UiScreen& screen, const Row& row, const size_t group, const fui::Rect rect) {
  auto& target = screen.target();
  const fui::TextStyle body = screen.theme().bodyText;
  fui::TextStyle small = screen.theme().smallText;
  small.align = fui::TextAlign::Right;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t smallHeight = target.lineHeight(small.font);
  auto left = static_cast<int16_t>(rect.x + kViewSide);
  const auto right = static_cast<int16_t>(rect.x + rect.width - kViewSide);
  target.bitmap(fui::Rect{left, static_cast<int16_t>(rect.y + (rect.height - kIconSize) / 2), kIconSize, kIconSize},
                fui::bitmapFromIcon(*kGroupIcons[group]), fui::BitmapMode::Contain);
  left = static_cast<int16_t>(left + kIconSize + kViewGap);
  const auto width = static_cast<int16_t>(right - left);
  int16_t end = 0;  // taken from the title's width
  if (row.detail[0] != '\0') {
    end = std::min<int16_t>(static_cast<int16_t>(target.measureText(small.font, row.detail, small).width),
                            static_cast<int16_t>(width / 2));
    target.text(fui::Rect{static_cast<int16_t>(right - end),
                          static_cast<int16_t>(rect.y + (rect.height - smallHeight) / 2), end, smallHeight},
                row.detail, small);
  } else if (row.linked) {
    end = static_cast<int16_t>(kPimLinkMark.width);
    target.bitmap(fui::Rect{static_cast<int16_t>(right - end),
                            static_cast<int16_t>(rect.y + (rect.height - kPimLinkMark.height) / 2), end,
                            static_cast<int16_t>(kPimLinkMark.height)},
                  kPimLinkMark, fui::BitmapMode::Center);
  }
  const auto titleWidth = std::max<int16_t>(0, static_cast<int16_t>(width - (end > 0 ? end + kViewGap : 0)));
  target.text(fui::Rect{left, static_cast<int16_t>(rect.y + (rect.height - bodyHeight) / 2), titleWidth, bodyHeight},
              row.title.empty() ? tr(STR_PIM_UNTITLED) : row.title.c_str(), body);
}

void ProjectViewScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  auto& target = screen.target();
  if (!found) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    target.text(content, tr(STR_PIM_PROJECT_GONE), style);
    return;
  }
  const fui::TextStyle body = screen.theme().bodyText;
  fui::TextStyle small = screen.theme().smallText;
  fui::TextStyle heading = body;
  heading.bold = true;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t smallHeight = target.lineHeight(small.font);
  const auto titleHeight = static_cast<int16_t>(renderer.getLineHeight(kTitleFont));
  const auto left = static_cast<int16_t>(content.x + kViewSide);
  const auto width = static_cast<int16_t>(content.width - 2 * kViewSide);
  const int16_t rowHeight = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  // As the other views: each tappable line at least the minimum touch height.
  const auto lineStep = static_cast<int16_t>(std::max<int16_t>(bodyHeight, kMinLineHeight) + kViewGap);
  const auto lineInset = static_cast<int16_t>((lineStep - kViewGap - bodyHeight) / 2);
  const auto headHeight = static_cast<int16_t>(titleHeight + kViewGap);
  wrapNotes(screen, description, width);
  const size_t noteCount = description.empty() ? 0 : noteLines.size();
  const size_t descriptionLines = std::min(noteCount, kDescriptionLines);
  const auto descriptionHeight =
      static_cast<int16_t>(descriptionLines > 0 ? descriptionLines * smallHeight + kViewGap : 0);

  // Pages: page 1 has the name, the dates and the description above the
  // sections; each page has the arrows when there are several.
  const auto bodyHeightLeft = static_cast<int16_t>(content.height - kViewTop);
  pim::ui::OverviewSizes sizes;
  sizes.firstHeight =
      static_cast<int16_t>(bodyHeightLeft - headHeight - static_cast<int16_t>(kLines) * lineStep - descriptionHeight);
  sizes.height = bodyHeightLeft;
  sizes.headingHeight = kHeadingHeight;
  sizes.rowHeight = rowHeight;
  sizes.maxTaps = static_cast<uint8_t>(kContentTaps - 2);  // 2: the arrows
  sizes.firstTaps = static_cast<uint8_t>(1 + kLines + (descriptionLines > 0 ? 1 : 0));
  sizes.headingTaps = 0;  // headings are not tapped (D18)
  sizes.rowTaps[0] = 2;   // a task row and its tick box
  size_t counts[kProjectGroupCount];
  counts[0] = tasks.size();
  for (size_t g = 1; g < kProjectGroupCount; ++g) counts[g] = groupStart[g + 1] - groupStart[g];
  pim::ui::overviewPages(counts, sizes, pages);
  if (pages.size() > 1) {  // room for the arrows at the bottom
    sizes.firstHeight = static_cast<int16_t>(sizes.firstHeight - pim::ui::kMinTouchSize);
    sizes.height = static_cast<int16_t>(sizes.height - pim::ui::kMinTouchSize);
    pim::ui::overviewPages(counts, sizes, pages);
  }
  setPageCount(static_cast<uint16_t>(std::min<size_t>(pages.size(), UINT16_MAX)));
  const size_t count = pages.size();
  const size_t shown = std::min<size_t>(viewPage, count - 1);

  auto y = static_cast<int16_t>(content.y + kViewTop);
  if (shown == 0) {
    screen.frame().hit(fui::Rect{content.x, y, content.width, titleHeight}, kFieldAction, kTitlePart, fui::InputTouch);
    drawViewTitle(kTitleFont, left, y, width, name.empty() ? tr(STR_PIM_UNTITLED) : name.c_str());
    y = static_cast<int16_t>(y + headHeight);
    const char* const labels[kLines] = {tr(STR_PIM_PROJECT_START_DATE), tr(STR_PIM_PROJECT_TARGET_DATE)};
    for (size_t i = 0; i < kLines; ++i) {
      drawLabelled(screen, fui::Rect{content.x, static_cast<int16_t>(y + lineInset), content.width, bodyHeight},
                   labels[i], values[i]);
      screen.frame().hit(fui::Rect{content.x, y, content.width, lineStep}, kFieldAction, static_cast<int16_t>(i),
                         fui::InputTouch);
      y = static_cast<int16_t>(y + lineStep);
    }
    if (descriptionLines > 0) {
      screen.frame().hit(fui::Rect{content.x, y, content.width, static_cast<int16_t>(descriptionHeight - kViewGap)},
                         kFieldAction, kDescriptionPart, fui::InputTouch);
      for (size_t i = 0; i < descriptionLines; ++i) {
        const fui::Rect line{content.x, y, content.width, smallHeight};
        if (i + 1 == kDescriptionLines && noteCount > kDescriptionLines) {
          target.text(fui::Rect{left, y, width, smallHeight}, "...", small);
        } else {
          drawNoteLine(screen, line, description, i);
        }
        y = static_cast<int16_t>(y + smallHeight);
      }
      y = static_cast<int16_t>(y + kViewGap);
    }
    if (rows.empty() && tasks.empty()) {  // D18: the empty project
      fui::TextStyle centred = body;
      centred.align = fui::TextAlign::Center;
      y = static_cast<int16_t>(y + kViewGap);
      target.text(fui::Rect{left, y, width, bodyHeight}, tr(STR_PIM_PROJECT_EMPTY), centred);
      small.align = fui::TextAlign::Center;
      small.maxLines = 2;
      target.text(fui::Rect{left, static_cast<int16_t>(y + bodyHeight + kViewGap), width,
                            static_cast<int16_t>(2 * smallHeight)},
                  tr(STR_PIM_PROJECT_EMPTY_HINT), small);
      return;
    }
  }
  const OverviewPage page = pages[shown];
  const OverviewPage end = shown + 1 < count ? pages[shown + 1] : OverviewPage{};
  const auto bodyInset = static_cast<int16_t>((kHeadingHeight - bodyHeight) / 2);
  // Black: light grey is dithered and a 1 px line on an odd row would not show.
  const fui::Paint divider = fui::Paint::solid(fui::Color::Black);
  char text[96];
  for (size_t g = page.group; g < kProjectGroupCount; ++g) {
    const size_t groupRows = counts[g];
    const size_t first = g == page.group ? page.row : 0;
    if (groupRows == 0 || first >= groupRows) continue;
    if (!before(g, first, end)) break;
    // "Tasks (6)", or "Tasks (continued)" on the page after; the icon first.
    if (first > 0) {
      snprintf(text, sizeof(text), tr(STR_PIM_PROJECT_CONTINUED_FORMAT), groupName(g));
    } else {
      // The rows shown, so the count never contradicts them (Tasks: open subtasks of members too).
      snprintf(text, sizeof(text), tr(STR_PIM_PROJECT_SECTION_FORMAT), groupName(g), static_cast<unsigned>(groupRows));
    }
    target.bitmap(fui::Rect{left, static_cast<int16_t>(y + (kHeadingHeight - kIconSize) / 2), kIconSize, kIconSize},
                  fui::bitmapFromIcon(*kGroupIcons[g]), fui::BitmapMode::Contain);
    const auto headingLeft = static_cast<int16_t>(left + kIconSize + kViewGap);
    target.text(fui::Rect{headingLeft, static_cast<int16_t>(y + bodyInset),
                          static_cast<int16_t>(left + width - headingLeft), bodyHeight},
                text, heading);
    y = static_cast<int16_t>(y + kHeadingHeight);
    for (size_t r = first; r < groupRows && before(g, r, end); ++r) {
      const size_t index = g == 0 ? r : tasks.size() + groupStart[g] + r;  // the row's tap value
      const fui::Rect rect{content.x, y, content.width, rowHeight};
      const bool tappable = index <= INT16_MAX;  // a tap's value is 16 bits
      // Registered first, so a tick box registered after it wins where they overlap.
      if (tappable) {
        screen.frame().hit(rect, kRowAction, static_cast<int16_t>(index), fui::InputTouch | fui::InputLongPress);
      }
      if (g == 0) {
        const fui::Rect box = drawTaskRow(*this, screen, tasks[r], rect, tasks[r].task.depth);
        if (tappable && box.width > 0) screen.frame().hit(box, kTickAction, static_cast<int16_t>(r), fui::InputTouch);
      } else {
        drawRow(screen, rows[groupStart[g] + r], g, rect);
      }
      // A thin line under each row (D18).
      target.fill(fui::Rect{left, static_cast<int16_t>(y + rowHeight - 1), width, 1}, divider);
      y = static_cast<int16_t>(y + rowHeight);
    }
  }
  drawPageArrows(screen, content, static_cast<uint16_t>(shown), static_cast<uint16_t>(count));
}

#endif  // CROSSPDA_PIM
