#if CROSSPDA_PIM

#include "ProjectViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimFrameLayout.h>
#include <PimNoteEdit.h>
#include <PimTrash.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>

#include "PimDeviceTime.h"
#include "PimEditorActivity.h"
#include "PimNavigation.h"
#include "PimRowText.h"
#include "PimService.h"
#include "ProjectText.h"
#include "TaskRows.h"
#include "fontIds.h"

namespace fui = freeink::ui;
using pim::ui::kProjectGroupCount;
using pim::ui::OverviewPage;
using pim::ui::ProjectGroup;

namespace {

constexpr int16_t kTabHeight = 44;
constexpr int16_t kHeadingHeight = pim::ui::kMinTouchSize;
constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;
constexpr int16_t kTabPadding = 12;
constexpr size_t kDescriptionLines = 3;  // more ends in "..."; the editor shows all
constexpr uint8_t kTabs = 5;
constexpr int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif

// The role each group's rows open as.
constexpr uint8_t kGroupRoles[kProjectGroupCount] = {pim::kRoleTask, pim::kRoleEvent, pim::kRoleNote,
                                                     pim::kRoleContact};

uint32_t today() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  return PIM_SERVICE.localNow(date, seconds) ? date : 0;
}

const char* groupName(const size_t group) {
  switch (static_cast<ProjectGroup>(group)) {
    case ProjectGroup::OpenTasks:
      return tr(STR_PIM_PROJECT_OPEN_TASKS);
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

// A row's detail: a task's due or missed date as the Tasks list shows it,
// an event's date and time, or "Earlier".
void rowDetail(const pim::PimStore& store, const pim::ui::ProjectRow& row, const ProjectGroup group, char* out,
               const size_t size) {
  out[0] = '\0';
  const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
  if (group == ProjectGroup::OpenTasks) {
    pim::ui::TaskRow task;
    task.id = row.id;
    task.due = row.date;
    task.missed = row.missed;
    TaskRowView view;
    if (fillTaskRow(store, task, order, view)) snprintf(out, size, "%s", view.due);
    return;
  }
  if (group != ProjectGroup::Events) return;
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
  registerPages();
  load();
}

void ProjectViewScreen::load() {
  pim::Item card;
  const bool ok =
      PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, card) && card.has(pim::kRoleProject) && !card.trashedAt;
  char text[kLines][kValueSize] = {};
  pim::PVector<Row> loaded;
  size_t starts[kProjectGroupCount + 1] = {};
  if (ok) {
    status = card.shownProjectStatus();
    priority = card.shownProjectPriority();
    startDate = card.projectStart.value_or(0);
    targetDate = card.projectTarget.value_or(0);
    snprintf(text[kStatusPart], kValueSize, "%s", project_text::statusText(status));
    snprintf(text[kPriorityPart], kValueSize, "%s", project_text::priorityText(priority));
    project_text::dateText(startDate, tr(STR_PIM_PROJECT_NO_DATE), text[kStartPart], kValueSize);
    project_text::dateText(targetDate, tr(STR_PIM_PROJECT_NO_DATE), text[kTargetPart], kValueSize);
    // The groups are read here, on opening and after each change, never per draw.
    const pim::PimStore& store = PIM_SERVICE.store();
    const pim_time::DeviceLocalTime device;
    const pim::ui::EventTimes times(device, &pim_time::tableRule);
    pim::ui::ProjectGroups groups;
    pim::ui::projectGroups(store, times, item, today(), groups);
    size_t total = 0;
    for (size_t g = 0; g < kProjectGroupCount; ++g) total += groups.rows[g].size();
    loaded.reserve(total);
    for (size_t g = 0; g < kProjectGroupCount; ++g) {
      starts[g] = loaded.size();
      for (const pim::ui::ProjectRow& member : groups.rows[g]) {
        const pim::ItemSummary* summary = store.summary(member.id);
        if (summary == nullptr) continue;
        Row row;
        row.id = member.id;
        row.date = member.date;
        row.title = summary->title;
        rowDetail(store, member, static_cast<ProjectGroup>(g), row.detail, sizeof(row.detail));
        loaded.push_back(std::move(row));
      }
    }
    starts[kProjectGroupCount] = loaded.size();
  }
  {
    RenderLock lock;
    found = ok;
    name.swap(card.title);
    description.swap(card.body);
    memcpy(values, text, sizeof(values));
    rows.swap(loaded);
    memcpy(groupStart, starts, sizeof(groupStart));
    drawn = false;
  }
  app.clearTapFlash();  // the pressed index would mark a row of the new list
  requestUpdate();
}

// ---- Record bar ----

// D11: Task, Event, Note, Contact or Existing item..., each joining the
// project without asking for a notebook.
void ProjectViewScreen::onNew() {
  if (!PIM_SERVICE.isOpen() || !found) return;
  const char* options[] = {tr(STR_PIM_ROLE_TASK), tr(STR_PIM_ROLE_EVENT), tr(STR_PIM_ROLE_NOTE),
                           tr(STR_PIM_ROLE_CONTACT), tr(STR_PIM_PROJECT_EXISTING_ITEM)};
  showOptions(tr(STR_PIM_NEW), options, 5, 0, [this](const int choice) { newMember(choice); });
}

void ProjectViewScreen::newMember(const int choice) {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::RecordId inbox = PIM_SERVICE.store().defaultNotebook();
  constexpr NewLink kJoin = NewLink::JoinProject;
  switch (choice) {
    case 0:
      // No notebook asked; the store files it in the default notebook until tasks-without-notebooks.
      newTask(pim::RecordId{}, pim::RecordId{}, item, kJoin);
      return;
    case 1: {
      const uint32_t date = today();
      if (date != 0) {
        newAppointment(date, inbox, -1, item, kJoin);
      } else {
        // No clock: the day first, as Link, New does.
        pickDate(tr(STR_PIM_DATE), 0,
                 [this, inbox](const uint32_t day) { newAppointment(day, inbox, -1, item, kJoin); });
      }
      return;
    }
    case 2:
      newNote(inbox, item, kJoin);
      return;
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
    case 4:
      // The link search's four tabs; projects, files and members are left out.
      chooseItem(
          tr(STR_PIM_PROJECT_ADD_ITEM), 0, [this](const pim::RecordId& chosen) { joinProject(chosen); },
          pim::kRoleTask);
      return;
    default:
      return;
  }
}

void ProjectViewScreen::joinProject(const pim::RecordId& member) {
  if (!PIM_SERVICE.isOpen()) return;
  if (!PIM_SERVICE.store().addToProject(member, item)) {
    LOG_ERR("PIM", "Not added to the project: %u", static_cast<unsigned>(PIM_SERVICE.store().lastError()));
    showMessage(tr(STR_PIM_PROJECT_ADD_ITEM), tr(STR_PIM_NOT_SAVED));
  }
  load();
}

// D11: Title, Status, Priority, Start date, Target date, Description, then
// Category, Private and Copy from the shared lines; no Move or Link.
void ProjectViewScreen::onDetails() {
  if (!found) return;
  const DetailsEntry own[] = {
      {tr(STR_PIM_TITLE), kTitlePart},
      {tr(STR_PIM_PROJECT_STATUS), kStatusPart},
      {tr(STR_PIM_PRIORITY), kPriorityPart},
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
    case kStatusPart:
      editStatus();
      return;
    case kPriorityPart:
      editPriority();
      return;
    case kStartPart:
    case kTargetPart: {
      // The choices of a task's Due date (D11).
      const bool target = part == kTargetPart;
      const uint32_t current = target ? targetDate : startDate;
      pickQuickDate(target ? tr(STR_PIM_PROJECT_TARGET_DATE) : tr(STR_PIM_PROJECT_START_DATE),
                    current != 0 ? current : today(), tr(STR_PIM_PROJECT_NO_DATE),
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

void ProjectViewScreen::editStatus() {
  const char* options[] = {project_text::statusText(pim::ProjectStatus::NotStarted),
                           project_text::statusText(pim::ProjectStatus::InProgress),
                           project_text::statusText(pim::ProjectStatus::Done)};
  showOptions(tr(STR_PIM_PROJECT_STATUS), options, 3, static_cast<int>(status) - 1, [this](const int choice) {
    if (choice < 0 || choice > 2) return;
    const auto picked = static_cast<pim::ProjectStatus>(choice + 1);
    saveItem([picked](pim::Item& record) {
      if (record.shownProjectStatus() == picked) return false;
      // Without a trusted clock the finish time is left out, not saved as 0.
      const int64_t now = PIM_SERVICE.nowMs();
      pim::setProjectStatus(record, picked, now);
      if (now == 0) record.projectFinishedAt.reset();
      return true;
    });
  });
}

void ProjectViewScreen::editPriority() {
  const char* options[] = {project_text::priorityText(pim::ProjectPriority::High),
                           project_text::priorityText(pim::ProjectPriority::Medium),
                           project_text::priorityText(pim::ProjectPriority::Low)};
  showOptions(tr(STR_PIM_PRIORITY), options, 3, static_cast<int>(priority) - 1, [this](const int choice) {
    if (choice < 0 || choice > 2) return;
    const auto picked = static_cast<pim::ProjectPriority>(choice + 1);
    saveItem([picked](pim::Item& record) {
      if (record.shownProjectPriority() == picked) return false;
      record.projectPriority = static_cast<uint8_t>(picked);
      return true;
    });
  });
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

// D11: past the first or last page, the previous or next project.
bool ProjectViewScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action != pim::ui::ButtonAction::Previous && action != pim::ui::ButtonAction::Next) return false;
  const int delta = action == pim::ui::ButtonAction::Next ? 1 : -1;
  if (!turnPage(delta) && found) openNeighbour(delta);
  return true;
}

void ProjectViewScreen::openNeighbour(const int delta) {
  // Opened over Share, the history's top is another screen's.
  if (!PIM_SERVICE.isOpen() || isOpenedOver()) return;
  const pim::PVector<pim::RecordId> list = pim::ui::projectList(PIM_SERVICE.store(), PIM_SERVICE.projectShow);
  const auto at = std::find(list.begin(), list.end(), item);
  if (at == list.end()) return;  // not in the list's Show... choice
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
  // The loop task is the only writer of `rows`, so it reads without the lock.
  const auto index = static_cast<size_t>(event.value);
  if (index >= self->rows.size()) return;
  size_t group = 0;
  while (group + 1 < kProjectGroupCount && index >= self->groupStart[group + 1]) ++group;
  const uint8_t role = kGroupRoles[group];
  const Row& row = self->rows[index];
  self->app.clearTapFlash();
  PimNavigation::openItem(self->renderer, self->mappedInput, viewOf(role), self->appSlot(), row.id,
                          role == pim::kRoleEvent ? row.date : 0);
}

// A tapped line opens its choices at once, as on the other views (design D40).
void ProjectViewScreen::onFieldEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ProjectViewScreen*>(user);
  if (!self->drawn || !self->found || event.value < 0) return;
  self->app.clearTapFlash();
  self->editPart(static_cast<uint8_t>(event.value));
}

// The five tabs (D9), their widths from the labels (pim::ui::fitSlots). Only
// Overview can be chosen while the member tabs aren't built.
void ProjectViewScreen::drawTabs(UiScreen& screen, const fui::Rect row) {
  const char* labels[kTabs] = {tr(STR_PIM_PROJECT_OVERVIEW), tr(STR_PIM_TASKS), tr(STR_PIM_EVENTS), tr(STR_PIM_NOTES),
                               tr(STR_PIM_CONTACTS)};
  fui::TextStyle text = screen.theme().bodyText;
  text.align = fui::TextAlign::Center;
  int16_t need[kTabs];
  int16_t widths[kTabs];
  for (uint8_t i = 0; i < kTabs; ++i) {
    need[i] = static_cast<int16_t>(screen.target().measureText(text.font, labels[i], text).width + 2 * kTabPadding);
  }
  pim::ui::fitSlots(row.width, need, kTabs, widths);
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.selected.background = fui::Paint::solid(fui::Color::Black);
  styles.selected.foreground = fui::Paint::solid(fui::Color::White);
  styles.active = styles.selected;
  styles.disabled = styles.normal;  // greyOut() does the greying
  auto x = row.x;
  for (uint8_t i = 0; i < kTabs; ++i) {
    fui::ButtonProps button;
    button.label = labels[i];
    button.state = i == 0 ? fui::StateSelected : fui::StateNormal;
    button.enabled = i == 0;
    button.styles = styles;
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.text = text;
    const fui::Rect cell{x, row.y, widths[i], row.height};
    screen.button(button, cell);
    if (i > 0) greyOut(cell);
    x = static_cast<int16_t>(x + widths[i]);
  }
}

void ProjectViewScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  auto& target = screen.target();
  if (!found) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    target.text(content, tr(STR_PIM_PROJECT_GONE), style);
    return;
  }
  drawTabs(screen, fui::Rect{content.x, content.y, content.width, kTabHeight});
  const fui::TextStyle body = screen.theme().bodyText;
  fui::TextStyle small = screen.theme().smallText;
  fui::TextStyle heading = body;
  heading.bold = true;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t smallHeight = target.lineHeight(small.font);
  const auto titleHeight = static_cast<int16_t>(renderer.getLineHeight(kTitleFont));
  const auto left = static_cast<int16_t>(content.x + kViewSide);
  const auto width = static_cast<int16_t>(content.width - 2 * kViewSide);
  // As the other views: each tappable line at least the minimum touch height.
  const auto lineStep = static_cast<int16_t>(std::max<int16_t>(bodyHeight, kMinLineHeight) + kViewGap);
  const auto lineInset = static_cast<int16_t>((lineStep - kViewGap - bodyHeight) / 2);
  const auto headHeight = static_cast<int16_t>(titleHeight + kViewGap);
  wrapNotes(screen, description, width);
  const size_t noteCount = description.empty() ? 0 : noteLines.size();
  const size_t descriptionLines = std::min(noteCount, kDescriptionLines);
  const auto descriptionHeight =
      static_cast<int16_t>(descriptionLines > 0 ? descriptionLines * smallHeight + kViewGap : 0);

  // Pages: page 1 has the name, the summary and the description above the
  // sections; each page has the tabs and, when there are several, the arrows.
  const auto bodyHeightLeft = static_cast<int16_t>(content.height - kTabHeight - kViewTop);
  pim::ui::OverviewSizes sizes;
  sizes.firstHeight =
      static_cast<int16_t>(bodyHeightLeft - headHeight - static_cast<int16_t>(kLines) * lineStep - descriptionHeight);
  sizes.height = bodyHeightLeft;
  sizes.headingHeight = kHeadingHeight;
  sizes.rowHeight = kRowHeight;
  sizes.maxTaps = static_cast<uint8_t>(kContentTaps - kTabs - 2);  // 2: the arrows
  sizes.firstTaps = static_cast<uint8_t>(1 + kLines + (descriptionLines > 0 ? 1 : 0));
  size_t counts[kProjectGroupCount];
  for (size_t g = 0; g < kProjectGroupCount; ++g) counts[g] = groupStart[g + 1] - groupStart[g];
  pim::ui::overviewPages(counts, sizes, pages);
  if (pages.size() > 1) {  // room for the arrows at the bottom
    sizes.firstHeight = static_cast<int16_t>(sizes.firstHeight - pim::ui::kMinTouchSize);
    sizes.height = static_cast<int16_t>(sizes.height - pim::ui::kMinTouchSize);
    pim::ui::overviewPages(counts, sizes, pages);
  }
  setPageCount(static_cast<uint16_t>(std::min<size_t>(pages.size(), UINT16_MAX)));
  const size_t count = pages.size();
  const size_t shown = std::min<size_t>(viewPage, count - 1);

  auto y = static_cast<int16_t>(content.y + kTabHeight + kViewTop);
  if (shown == 0) {
    screen.frame().hit(fui::Rect{content.x, y, content.width, titleHeight}, kFieldAction, kTitlePart, fui::InputTouch);
    drawViewTitle(kTitleFont, left, y, width, name.empty() ? tr(STR_PIM_UNTITLED) : name.c_str());
    y = static_cast<int16_t>(y + headHeight);
    const char* const labels[kLines] = {tr(STR_PIM_PROJECT_STATUS), tr(STR_PIM_PRIORITY),
                                        tr(STR_PIM_PROJECT_START_DATE), tr(STR_PIM_PROJECT_TARGET_DATE)};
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
    if (rows.empty()) {  // D11: the empty project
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
  const auto bodyInset = static_cast<int16_t>((kRowHeight - bodyHeight) / 2);
  const auto smallInset = static_cast<int16_t>((kRowHeight - smallHeight) / 2);
  small.align = fui::TextAlign::Right;
  char text[96];
  for (size_t g = page.group; g < kProjectGroupCount; ++g) {
    const size_t groupRows = counts[g];
    const size_t first = g == page.group ? page.row : 0;
    if (groupRows == 0 || first >= groupRows) continue;
    if (!before(g, first, end)) break;
    // "Open tasks (6)", or "Open tasks (continued)" on the page after.
    if (first > 0) {
      snprintf(text, sizeof(text), tr(STR_PIM_PROJECT_CONTINUED_FORMAT), groupName(g));
    } else {
      snprintf(text, sizeof(text), tr(STR_PIM_PROJECT_SECTION_FORMAT), groupName(g), static_cast<unsigned>(groupRows));
    }
    target.text(fui::Rect{left, static_cast<int16_t>(y + bodyInset), width, bodyHeight}, text, heading);
    y = static_cast<int16_t>(y + kHeadingHeight);
    for (size_t r = first; r < groupRows && before(g, r, end); ++r) {
      const size_t index = groupStart[g] + r;
      const Row& row = rows[index];
      int16_t detailWidth = 0;
      if (row.detail[0] != '\0') {
        detailWidth = static_cast<int16_t>(target.measureText(small.font, row.detail, small).width);
        target.text(fui::Rect{left, static_cast<int16_t>(y + smallInset), width, smallHeight}, row.detail, small);
      }
      const auto titleWidth = static_cast<int16_t>(width - (detailWidth > 0 ? detailWidth + kViewGap : 0));
      target.text(fui::Rect{left, static_cast<int16_t>(y + bodyInset), titleWidth, bodyHeight},
                  row.title.empty() ? tr(STR_PIM_UNTITLED) : row.title.c_str(), body);
      if (index <= INT16_MAX) {  // a tap's value is 16 bits
        screen.frame().hit(fui::Rect{content.x, y, content.width, kRowHeight}, kRowAction, static_cast<int16_t>(index),
                           fui::InputTouch);
      }
      y = static_cast<int16_t>(y + kRowHeight);
    }
  }
  drawPageArrows(screen, content, static_cast<uint16_t>(shown), static_cast<uint16_t>(count));
}

#endif  // CROSSPDA_PIM
