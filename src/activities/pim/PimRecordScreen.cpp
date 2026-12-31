#if CROSSPDA_PIM

#include "PimRecordScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimClipboard.h>
#include <PimEventEdit.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>
#include <PimProjects.h>
#include <PimSettings.h>
#include <PimTrash.h>
#include <PimViewSelection.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "CrossPointSettings.h"
#include "LinkSearchScreen.h"
#include "PimEditorActivity.h"
#include "PimListIcons.h"
#include "PimNavigation.h"
#include "PimService.h"
#include "PimTextRender.h"
#include "ShareScreen.h"
#include "activities/reader/DictionaryWordSelectActivity.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace fui = freeink::ui;

PimRecordScreen::PimRecordScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput,
                                 const pim::ui::AppSlot app, const pim::RecordId& item)
    : PimScreen(std::move(name), renderer, mappedInput, app), item(item) {}

const char* PimRecordScreen::actionLabel(const uint8_t index) const {
  if (selection.active) {
    const char* labels[] = {tr(STR_PIM_COPY), tr(STR_PIM_SHARE), tr(STR_LOOKUP)};
    return index < 3 ? labels[index] : "";
  }
  switch (index) {
    case kNew:
      return linkInNew() ? tr(STR_PIM_LINK) : tr(STR_PIM_NEW);
    case kDelete:
      return tr(STR_DELETE);
    default:
      return tr(STR_DETAILS);
  }
}

// New is off in a view opened over Share: it would leave the screens below.
// A view whose New is Link keeps it on: there it goes straight to the search.
bool PimRecordScreen::actionEnabled(const uint8_t index) const {
  if (selection.active) return true;
  return found && !(index == kNew && isOpenedOver() && !linkInNew());
}

bool PimRecordScreen::recordPrivate() const {
  const pim::PimStore& store = PIM_SERVICE.store();
  const pim::ItemSummary* summary = store.summary(item);
  return summary != nullptr && store.privateItem(*summary);
}

void PimRecordScreen::onAction(const uint8_t index) {
  if (selection.active) {
    selectionAction(index);
    return;
  }
  if (!found) return;
  switch (index) {
    case kNew:
      onNew();
      return;
    case kDelete:
      confirmDelete();
      return;
    case kDetails:
      onDetails();
      return;
    default:
      return;
  }
}

namespace {

// One whole sentence per role and count, so translators can agree the words.
StrId linkSentence(const uint8_t role, const bool many) {
  switch (role) {
    case pim::kRoleTask:
      return many ? StrId::STR_PIM_DELETE_LINKS_TASKS : StrId::STR_PIM_DELETE_LINKS_TASK;
    case pim::kRoleEvent:
      return many ? StrId::STR_PIM_DELETE_LINKS_EVENTS : StrId::STR_PIM_DELETE_LINKS_EVENT;
    case pim::kRoleContact:
      return many ? StrId::STR_PIM_DELETE_LINKS_CONTACTS : StrId::STR_PIM_DELETE_LINKS_CONTACT;
    case pim::kRoleNote:
      return many ? StrId::STR_PIM_DELETE_LINKS_NOTES : StrId::STR_PIM_DELETE_LINKS_NOTE;
    default:
      return many ? StrId::STR_PIM_DELETE_LINKS_ITEMS : StrId::STR_PIM_DELETE_LINKS_ITEM;
  }
}

}  // namespace

void PimRecordScreen::confirmDelete() {
  const pim::RecordId id = item;
  if (!PIM_SERVICE.isOpen()) return;
  pim::PimStore& store = PIM_SERVICE.store();
  const pim::ItemSummary* summary = store.summary(id);
  if (!summary) return;
  // Spec pim-item-screens "Deleting asks for confirmation and names the effect"
  // and "Trash screen". The title is shortened so both sentences fit the popup.
  char title[48];
  pim::ui::shortTitle(summary->title.empty() ? tr(STR_PIM_UNTITLED) : summary->title.c_str(), title, sizeof(title), 40);
  char message[320];
  const int n = snprintf(message, sizeof(message), tr(STR_PIM_DELETE_TRASH_FORMAT), title);
  char effect[200];
  deleteEffectSentence(effect, sizeof(effect));
  if (effect[0] != '\0' && n >= 0 && static_cast<size_t>(n) < sizeof(message)) {
    snprintf(message + n, sizeof(message) - n, " %s", effect);
  }
  confirmAction(tr(STR_DELETE), message, tr(STR_DELETE), [this, id] {
    if (!PIM_SERVICE.store().trashItem(id)) {
      LOG_ERR("PIM", "Not moved to Trash");
      return;
    }
    leaveDeleted();
  });
}

void PimRecordScreen::deleteEffectSentence(char* out, const size_t size) const {
  out[0] = '\0';
  const pim::ui::DeleteEffect effect = pim::ui::deleteEffect(PIM_SERVICE.store(), item);
  if (effect.linked > 0) {
    snprintf(out, size, I18N.get(linkSentence(effect.role, effect.linked > 1)), static_cast<unsigned>(effect.linked));
  }
}

void PimRecordScreen::leaveDeleted() {
  if (isOpenedOver()) {
    finish();
    return;
  }
  if (!PimNavigation::back(renderer, mappedInput)) PimNavigation::openApp(renderer, mappedInput, appSlot());
}

namespace {

constexpr int16_t kLinkedRowHeight = 44;
constexpr int16_t kSide = 16;
constexpr int16_t kRoleWidth = 92;  // "Contact" in the bold small font
constexpr size_t kMaxListed = 40;   // in a popup list (all linked items, an item's projects)
const fui::BitmapRef kLinkMark = fui::bitmapFromIcon(icon_pim_link_20);

}  // namespace

const char* PimRecordScreen::roleLabel(const uint8_t role) {
  switch (role) {
    case pim::kRoleTask:
      return tr(STR_PIM_ROLE_TASK);
    case pim::kRoleEvent:
      return tr(STR_PIM_ROLE_EVENT);
    case pim::kRoleContact:
      return tr(STR_PIM_ROLE_CONTACT);
    case pim::kRoleFile:
      return tr(STR_PIM_ROLE_FILE);
    default:
      return tr(STR_PIM_ROLE_NOTE);
  }
}

PimNavigation::ScreenKind PimRecordScreen::viewOf(const uint8_t role) {
  switch (role) {
    case pim::kRoleTask:
      return PimNavigation::kScreenTaskView;
    case pim::kRoleEvent:
      return PimNavigation::kScreenEventView;
    case pim::kRoleContact:
      return PimNavigation::kScreenContactView;
    case pim::kRoleProject:
      return PimNavigation::kScreenProjectView;
    default:
      return PimNavigation::kScreenNoteView;
  }
}

void PimRecordScreen::registerLinked() { app.on(kLinkedAction, &PimRecordScreen::onLinkedEvent, this); }

void PimRecordScreen::loadLinked() {
  pim::PVector<LinkedRow> rows;
  pim::PVector<pim::RecordId> projects;
  pim::PString names;
  if (PIM_SERVICE.isOpen()) {
    const pim::PimStore& store = PIM_SERVICE.store();
    // The Projects row, in the Projects list's order; most items are in no
    // project, so the projects aren't listed for them.
    if (!store.projectsOf(item).empty()) {
      for (const pim::ui::ProjectChoice& choice : pim::ui::projectChoices(store, item)) {
        if (!choice.member) continue;
        const pim::ItemSummary* project = store.summary(choice.id);
        if (!names.empty()) names += ", ";
        names += project->title.empty() ? tr(STR_PIM_UNTITLED) : project->title.c_str();
        projects.push_back(choice.id);
      }
    }
    // A note's attachments first, by name and size (pim-projects D7).
    pim::ui::forEachAttachment(
        PIM_SERVICE.store(), item,
        [](void* context, const pim::RecordId& id, const pim::PString& name, const uint64_t bytes) {
          char size[24];
          pim::ui::formatFileSize(bytes, size, sizeof(size));
          char text[64];
          snprintf(text, sizeof(text), tr(STR_PIM_ATTACHMENT_SUFFIX_FORMAT), size);
          LinkedRow row;
          row.id = id;
          row.role = pim::kRoleFile;
          row.title = name;
          row.detail = text;
          static_cast<pim::PVector<LinkedRow>*>(context)->push_back(std::move(row));
        },
        &rows);
    const pim::PVector<pim::ui::LinkedItem> items = pim::ui::linkedItems(store, item);
    rows.reserve(rows.size() + items.size());
    for (const pim::ui::LinkedItem& linkedItem : items) {
      const pim::ItemSummary* summary = store.summary(linkedItem.id);
      if (!summary) continue;
      LinkedRow row;
      row.id = linkedItem.id;
      row.role = linkedItem.role;
      row.title = summary->title;
      rows.push_back(std::move(row));
    }
  }
  {
    RenderLock lock;
    linked.swap(rows);
    projectIds.swap(projects);
    projectNames.swap(names);
  }  // the old rows are freed after the lock
}

int16_t PimRecordScreen::linkedHeight() const { return static_cast<int16_t>(linkedTaps() * kLinkedRowHeight); }

void PimRecordScreen::drawLinked(UiScreen& screen, const fui::Rect area) {
  auto& target = screen.target();
  const fui::TextStyle body = screen.theme().bodyText;
  fui::TextStyle role = screen.theme().smallText;
  role.bold = true;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t roleHeight = target.lineHeight(role.font);
  // With more than fit, the last row lists them all.
  const bool more = linked.size() > kMaxLinkedRows;
  const size_t rows = std::min<size_t>(linked.size(), kMaxLinkedRows);
  const auto left = static_cast<int16_t>(area.x + kSide);
  const auto iconY = static_cast<int16_t>((kLinkedRowHeight - kLinkMark.height) / 2);
  const auto textX = static_cast<int16_t>(left + kLinkMark.width + 8);
  auto top = area.y;
  if (!projectIds.empty()) {  // "Projects: Bathroom renovation, Kitchen" (pim-projects D11)
    const fui::Rect rect{area.x, top, area.width, kLinkedRowHeight};
    drawLabelled(
        screen,
        fui::Rect{area.x, static_cast<int16_t>(top + (kLinkedRowHeight - bodyHeight) / 2), area.width, bodyHeight},
        tr(STR_PIM_PROJECTS), projectNames.c_str());
    screen.frame().hit(rect, kLinkedAction, kProjectsRow, fui::InputTouch);
    top = static_cast<int16_t>(top + kLinkedRowHeight);
  }
  for (size_t i = 0; i < rows; ++i) {
    const fui::Rect rect{area.x, static_cast<int16_t>(top + i * kLinkedRowHeight), area.width, kLinkedRowHeight};
    const bool moreRow = more && i + 1 == rows;
    target.bitmap(fui::Rect{left, static_cast<int16_t>(rect.y + iconY), static_cast<int16_t>(kLinkMark.width),
                            static_cast<int16_t>(kLinkMark.height)},
                  kLinkMark, fui::BitmapMode::Center);
    // The title in the labelled rows' value column (drawLabelled); a file
    // has no role label, so its name and size get the room.
    const bool file = !moreRow && linked[i].role == pim::kRoleFile;
    const auto titleX = static_cast<int16_t>(moreRow || file ? textX : left + kLabelWidth);
    const auto titleWidth = static_cast<int16_t>(area.x + area.width - kSide - titleX);
    char text[48];
    const char* shown = text;
    if (moreRow) {
      // At least 2: the row shows only with more than kMaxLinkedRows items.
      snprintf(text, sizeof(text), tr(STR_PIM_MORE_LINKED_FORMAT), static_cast<unsigned>(linked.size() - i));
    } else {
      if (!file) {
        target.text(fui::Rect{textX, static_cast<int16_t>(rect.y + (kLinkedRowHeight - roleHeight) / 2), kRoleWidth,
                              roleHeight},
                    roleLabel(linked[i].role), role);
      }
      shown = linked[i].title.empty() ? tr(STR_PIM_UNTITLED) : linked[i].title.c_str();
    }
    fui::Rect titleRect{titleX, static_cast<int16_t>(rect.y + (kLinkedRowHeight - bodyHeight) / 2), titleWidth,
                        bodyHeight};
    if (file) {  // the name is cut, never the size and mark after it
      const char* detail = linked[i].detail.c_str();
      const int16_t detailWidth = target.measureText(body.font, detail, body).width;
      titleRect.width = static_cast<int16_t>(
          std::max(0, std::min<int>(target.measureText(body.font, shown, body).width, titleWidth - detailWidth)));
      target.text(titleRect, shown, body);
      titleRect.x = static_cast<int16_t>(titleRect.x + titleRect.width);
      titleRect.width = static_cast<int16_t>(titleX + titleWidth - titleRect.x);
      shown = detail;
    }
    target.text(titleRect, shown, body);
    // A long press opens Modify link (spec "Linked items are on the view");
    // on a file it only shows the message, as a tap.
    screen.frame().hit(rect, kLinkedAction, moreRow ? kMoreLinked : static_cast<int16_t>(i),
                       fui::InputTouch | fui::InputLongPress);
  }
}

void PimRecordScreen::onLinkedEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<PimRecordScreen*>(user);
  if (event.value == kMoreLinked) {
    self->showAllLinked();
    return;
  }
  if (event.value == kProjectsRow) {
    self->openProjects();
    return;
  }
  // The loop task is the only writer of `linked`, so it reads without the lock.
  if (event.value < 0 || static_cast<size_t>(event.value) >= self->linked.size()) return;
  const LinkedRow& row = self->linked[event.value];
  if (event.longPress && row.role != pim::kRoleFile) {  // an attachment's link can't change
    self->modifyLink(row.id, row.role);
  } else {
    self->openLinked(row.id, row.role);
  }
}

// Spec pim-navigation "Following a link": pushed in the current app, so Back returns here.
// Not from a view opened over Share: it would leave the screens below.
void PimRecordScreen::openLinked(const pim::RecordId& id, const uint8_t role) {
  if (role == pim::kRoleFile) {  // no bytes on the device in v1 (D7): a message, over Share too
    showMessage(tr(STR_PIM_ROLE_FILE), tr(STR_PIM_OPEN_ON_COMPUTER));
    return;
  }
  if (!PIM_SERVICE.isOpen() || isOpenedOver()) return;
  const pim::ItemSummary* summary = PIM_SERVICE.store().summary(id);
  if (!summary || summary->is(pim::ItemSummary::kTrashed) || !(summary->roles & role)) {
    reload();
    return;
  }
  app.clearTapFlash();
  PimNavigation::openItem(renderer, mappedInput, viewOf(role), appSlot(), id);
}

void PimRecordScreen::showAllLinked() {
  const size_t count = std::min(linked.size(), kMaxListed);
  std::vector<std::string> labels;
  pim::PVector<std::pair<pim::RecordId, uint8_t>> targets;  // and the main role
  labels.reserve(count);
  targets.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    const LinkedRow& row = linked[i];
    char label[96];
    const char* role = roleLabel(row.role);
    const char* title = row.title.empty() ? tr(STR_PIM_UNTITLED) : row.title.c_str();
    char name[96];
    if (!row.detail.empty()) {  // a file: the name cut so the size and mark stay
      const size_t fixed = strlen(tr(STR_PIM_LINKED_ROW_FORMAT)) - 4 + strlen(role) + row.detail.size();
      pim::ui::shortTitle(title, name, sizeof(name), fixed + 1 < sizeof(label) ? sizeof(label) - fixed - 1 : 0);
      strncat(name, row.detail.c_str(), sizeof(name) - strlen(name) - 1);
      title = name;
    }
    snprintf(label, sizeof(label), tr(STR_PIM_LINKED_ROW_FORMAT), role, title);
    labels.emplace_back(label);
    targets.emplace_back(row.id, row.role);
  }
  // Short-lived: the popup copies the labels.
  std::vector<const char*> options;
  options.reserve(count);
  for (const std::string& label : labels) options.push_back(label.c_str());
  openFromList(tr(STR_PIM_LINKED), options.data(), std::move(targets));
}

void PimRecordScreen::openFromList(const char* title, const char* const* labels,
                                   pim::PVector<std::pair<pim::RecordId, uint8_t>> targets) {
  // Counted before the call: the capture below moves `targets` away.
  const int count = static_cast<int>(targets.size());
  showOptions(title, labels, count, 0, [this, targets = std::move(targets)](const int choice) {
    if (choice >= 0 && static_cast<size_t>(choice) < targets.size()) {
      openLinked(targets[choice].first, targets[choice].second);
    }
  });
}

void PimRecordScreen::openProjects() {
  // The loop task is the only writer of `projectIds`, so it reads without the lock.
  if (projectIds.size() == 1) {
    openLinked(projectIds[0], pim::kRoleProject);
    return;
  }
  if (!PIM_SERVICE.isOpen() || projectIds.empty()) return;
  const size_t count = std::min(projectIds.size(), kMaxListed);
  std::vector<const char*> labels;                          // the popup copies them
  pim::PVector<std::pair<pim::RecordId, uint8_t>> targets;  // a copy: a reload may change the row meanwhile
  labels.reserve(count);
  targets.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    const pim::ItemSummary* project = PIM_SERVICE.store().summary(projectIds[i]);
    labels.push_back(project == nullptr || project->title.empty() ? tr(STR_PIM_UNTITLED) : project->title.c_str());
    targets.emplace_back(projectIds[i], pim::kRoleProject);
  }
  openFromList(tr(STR_PIM_PROJECTS), labels.data(), std::move(targets));
}

void PimRecordScreen::pickProjects(const pim::RecordId& focusOn) {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::PimStore& store = PIM_SERVICE.store();
  // The item's projects first, so a cut list can still untick each.
  pim::PVector<pim::ui::ProjectChoice> choices = pim::ui::projectChoices(store, item);
  const size_t shown = std::min(choices.size(), kMaxListed);
  std::vector<std::string> labels;
  labels.reserve(shown);
  // A project no longer in the list (deleted meanwhile): the last project line.
  int focus = pim::isZeroId(focusOn) || shown == 0 ? 0 : static_cast<int>(shown) - 1;
  for (size_t i = 0; i < shown; ++i) {
    const pim::ItemSummary* project = store.summary(choices[i].id);
    char title[80];
    pim::ui::shortTitle(project->title.empty() ? tr(STR_PIM_UNTITLED) : project->title.c_str(), title, sizeof(title),
                        72);
    char label[96];
    snprintf(label, sizeof(label), choices[i].member ? "[x] %s" : "[  ] %s", title);
    labels.emplace_back(label);
    if (choices[i].id == focusOn) focus = static_cast<int>(i);
  }
  std::vector<const char*> options;
  options.reserve(labels.size() + 1);
  for (const std::string& label : labels) options.push_back(label.c_str());
  options.push_back(tr(STR_PIM_PROJECT_NEW_ENTRY));
  showOptions(tr(STR_PIM_PROJECTS), options.data(), static_cast<int>(options.size()), focus,
              [this, shown, choices = std::move(choices)](const int choice) {
                if (!PIM_SERVICE.isOpen() || choice < 0) return;
                pim::PimStore& store = PIM_SERVICE.store();
                if (static_cast<size_t>(choice) == shown) {
                  newProject([this](const pim::RecordId& project) {
                    if (!PIM_SERVICE.store().addToProject(item, project)) {
                      LOG_ERR("PIM", "Not added to the new project: %u",
                              static_cast<unsigned>(PIM_SERVICE.store().lastError()));
                      showMessage(tr(STR_PIM_PROJECTS), tr(STR_PIM_NOT_SAVED));
                    }
                    reload();
                  });
                  return;
                }
                if (static_cast<size_t>(choice) > shown) return;
                // The tick asks for the opposite of the line shown; a store that
                // already matches (a sync, or another view) is left as it is.
                const pim::ui::ProjectChoice picked = choices[choice];
                const bool want = !picked.member;
                const bool saved =
                    pim::ui::inProject(store, item, picked.id) == want ||
                    (want ? store.addToProject(item, picked.id) : store.removeFromProject(item, picked.id));
                if (!saved) {
                  LOG_ERR("PIM", "Project not changed: %u", static_cast<unsigned>(store.lastError()));
                  showMessage(tr(STR_PIM_PROJECTS), tr(STR_PIM_NOT_SAVED));
                }
                reload();
                if (saved) pickProjects(picked.id);  // the focus stays on the project ticked
              });
}

uint32_t PimRecordScreen::todayOrZero() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  return PIM_SERVICE.localNow(date, seconds) ? date : 0;
}

// Spec "Link offers New and Existing" (design D40).
void PimRecordScreen::showLink() {
  if (isOpenedOver()) {  // New opens the new item, leaving the screens below
    chooseItem(tr(STR_PIM_LINK), 0, [this](const pim::RecordId& chosen) { linkHere(chosen); });
    return;
  }
  const char* options[] = {tr(STR_PIM_NEW), tr(STR_PIM_EXISTING)};
  showOptions(tr(STR_PIM_LINK), options, 2, 0, [this](const int choice) {
    if (choice == 0) newLinked();
    if (choice == 1) chooseItem(tr(STR_PIM_LINK), 0, [this](const pim::RecordId& chosen) { linkHere(chosen); });
  });
}

// New note, New task or New event: made in the record's notebook (a task in
// none), linked to it and opened; Back returns here.
void PimRecordScreen::newLinked() {
  const char* options[] = {tr(STR_PIM_NEW_NOTE), tr(STR_PIM_NEW_TASK), tr(STR_PIM_NEW_EVENT)};
  showOptions(tr(STR_PIM_NEW), options, 3, 0, [this](const int choice) {
    if (!PIM_SERVICE.isOpen()) return;
    const pim::RecordId into = pim::ui::newItemNotebook(notebook, PIM_SERVICE.store());
    switch (choice) {
      case 0:
        newNote(into, item);
        return;
      case 1:
        newTask(pim::RecordId{}, item);
        return;
      case 2: {
        const uint32_t today = todayOrZero();
        if (today != 0) {
          newAppointment(today, into, -1, item);
        } else {
          // No clock: the day first.
          pickDate(tr(STR_PIM_DATE), 0, [this, into](const uint32_t date) { newAppointment(date, into, -1, item); });
        }
        return;
      }
      default:
        return;
    }
  });
}

void PimRecordScreen::linkHere(const pim::RecordId& chosen) {
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().attach(item, chosen)) LOG_ERR("PIM", "Not linked");
  reload();
}

// Spec "Removing a link", "Editing a linked item", "Changing a link".
void PimRecordScreen::modifyLink(const pim::RecordId& id, const uint8_t role) {
  const char* options[] = {tr(STR_PIM_EDIT_LINKED_ITEM), tr(STR_PIM_EDIT_LINK), tr(STR_PIM_REMOVE_LINK)};
  showOptions(tr(STR_PIM_MODIFY_LINK), options, 3, 0, [this, id, role](const int choice) {
    if (choice == 0) {
      openLinked(id, role);  // its view edits each field with a tap
    } else if (choice == 1) {
      chooseItem(tr(STR_PIM_EDIT_LINK), 0, [this, id](const pim::RecordId& chosen) { replaceLink(id, chosen); }, role);
    } else if (choice == 2) {
      if (!PIM_SERVICE.isOpen() || !pim::ui::unlinkItems(PIM_SERVICE.store(), item, id)) {
        LOG_ERR("PIM", "Link not removed");
      }
      reload();
    }
  });
}

// Linked first, so a failure keeps the old link.
void PimRecordScreen::replaceLink(const pim::RecordId& old, const pim::RecordId& chosen) {
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().attach(item, chosen)) {
    LOG_ERR("PIM", "Not linked");
  } else if (!pim::ui::unlinkItems(PIM_SERVICE.store(), item, old)) {
    LOG_ERR("PIM", "Link not removed");
  }
  reload();
}

void PimRecordScreen::chooseItem(const char* title, const uint8_t roles,
                                 std::function<void(const pim::RecordId&)> onChosen, const uint8_t startRole) {
  if (!PIM_SERVICE.isOpen()) return;
  auto chosen = std::make_shared<pim::RecordId>();
  auto search = makeUniqueNoThrow<LinkSearchScreen>(renderer, mappedInput, appSlot(), title, item, roles, chosen, true,
                                                    startRole);
  if (!search) {
    LOG_ERR("PIM", "OOM: link search");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(search), [chosen, onChosen = std::move(onChosen)](const ActivityResult&) {
    if (*chosen != pim::RecordId{}) onChosen(*chosen);
  });
}

void PimRecordScreen::saveItem(const std::function<bool(pim::Item&)>& change) {
  pim::PimStore& store = PIM_SERVICE.store();
  pim::Item record;
  if (!PIM_SERVICE.isOpen() || !store.getItem(item, record) || record.trashedAt) {
    reload();
    return;
  }
  if (!change(record)) return;
  if (!store.saveItem(record)) {
    LOG_ERR("PIM", "Item not saved: %u", static_cast<unsigned>(store.lastError()));
    showMessage(tr(STR_DETAILS), tr(STR_PIM_NOT_SAVED));
  }
  reload();
}

void PimRecordScreen::saveShown(std::function<bool(pim::Item&)> change) { saveItem(change); }

void PimRecordScreen::editTitle(const pim::PString& current) {
  std::string start(current.c_str(), current.size());
  const size_t limit = std::max(pim::ui::kTitleEditMax, start.size());
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_TITLE), std::move(start),
                                                       PimEditorActivity::Mode::Title, limit);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: title keyboard");
    return;
  }
  keyboard->editsItem(item, recordPrivate());
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, opened = current](const ActivityResult& result) mutable {
    if (result.isCancelled) return;
    std::string text = std::get<KeyboardResult>(result.data).text;
    pim::PString typed = opened;  // an empty title keeps the old one
    pim::ui::titleFromTyping(text.c_str(), text.size(), typed);
    // A title a sync changed meanwhile is kept (pim::ui::typedFieldSave).
    saveShown([this, typed = std::move(typed), opened = std::move(opened)](pim::Item& record) {
      switch (pim::ui::typedFieldSave(record.title, opened, typed)) {
        case pim::ui::FieldSave::Same:
          return false;
        case pim::ui::FieldSave::ChangedElsewhere:
          showMessage(tr(STR_PIM_TITLE), tr(STR_PIM_TITLE_CHANGED_NOT_SAVED));
          return false;
        case pim::ui::FieldSave::Write:
          break;
      }
      record.title = typed;
      return true;
    });
  });
}

void PimRecordScreen::pickRepeat(const pim::ui::RepeatChoice current, const uint8_t weekdays, const uint32_t due,
                                 std::function<void(pim::ui::RepeatChoice, uint8_t)> onPicked) {
  // The owner's list (design D40), then "Custom repeat" for a rule set
  // elsewhere, which is kept if chosen.
  static constexpr pim::ui::RepeatChoice kChoices[] = {
      pim::ui::RepeatChoice::None,    pim::ui::RepeatChoice::Daily,  pim::ui::RepeatChoice::Weekly,
      pim::ui::RepeatChoice::Fortnightly, pim::ui::RepeatChoice::Monthly, pim::ui::RepeatChoice::Yearly,
      pim::ui::RepeatChoice::Weekdays, pim::ui::RepeatChoice::Other};
  constexpr int kSimple = 7;  // all but Other
  const int count = current == pim::ui::RepeatChoice::Other ? kSimple + 1 : kSimple;
  const char* options[kSimple + 1];
  int shown = 0;
  for (int i = 0; i < count; ++i) {
    options[i] = repeatLabel(kChoices[i]);
    if (kChoices[i] == current) shown = i;
  }
  // Every X day starts from the days set, or the due date's own weekday.
  const uint8_t start = weekdays != 0 ? weekdays : due != 0 ? static_cast<uint8_t>(1u << pim::weekdayOf(due)) : 0;
  showOptions(tr(STR_PIM_REPEAT), options, count, shown,
              [this, start, onPicked = std::move(onPicked)](const int choice) {
                if (choice < 0 || choice >= kSimple) return;  // Other: kept
                if (kChoices[choice] != pim::ui::RepeatChoice::Weekdays) {
                  onPicked(kChoices[choice], 0);
                  return;
                }
                pickWeekdays(start, [onPicked](const uint8_t days) {
                  if (days != 0) onPicked(pim::ui::RepeatChoice::Weekdays, days);
                });
              });
}

void PimRecordScreen::pickWeekdays(const uint8_t weekdays, std::function<void(uint8_t)> onDone, const int focus) {
  // "[x] Monday" ... "[  ] Sunday", then Done; each tick shows the list again.
  static constexpr StrId kDays[] = {StrId::STR_PIM_MONDAY, StrId::STR_PIM_TUESDAY,  StrId::STR_PIM_WEDNESDAY,
                                    StrId::STR_PIM_THURSDAY, StrId::STR_PIM_FRIDAY, StrId::STR_PIM_SATURDAY,
                                    StrId::STR_PIM_SUNDAY};
  char labels[7][32];
  const char* options[8];
  for (int day = 0; day < 7; ++day) {
    snprintf(labels[day], sizeof(labels[day]), (weekdays & (1u << day)) ? "[x] %s" : "[  ] %s", I18N.get(kDays[day]));
    options[day] = labels[day];
  }
  options[7] = tr(STR_DONE);
  showOptions(tr(STR_PIM_REPEAT_WEEKDAYS), options, 8, focus,
              [this, weekdays, onDone = std::move(onDone)](const int choice) {
                if (choice == 7) {
                  onDone(weekdays);
                } else if (choice >= 0 && choice < 7) {
                  pickWeekdays(static_cast<uint8_t>(weekdays ^ (1u << choice)), onDone, choice);  // focus stays
                }
              });
}

const char* PimRecordScreen::repeatLabel(const pim::ui::RepeatChoice choice) {
  switch (choice) {
    case pim::ui::RepeatChoice::Daily:
      return tr(STR_PIM_REPEAT_DAILY);
    case pim::ui::RepeatChoice::Weekly:
      return tr(STR_PIM_REPEAT_WEEKLY);
    case pim::ui::RepeatChoice::Fortnightly:
      return tr(STR_PIM_REPEAT_FORTNIGHTLY);
    case pim::ui::RepeatChoice::Monthly:
      return tr(STR_PIM_REPEAT_MONTHLY);
    case pim::ui::RepeatChoice::Yearly:
      return tr(STR_PIM_REPEAT_YEARLY);
    case pim::ui::RepeatChoice::Weekdays:
      return tr(STR_PIM_REPEAT_WEEKDAYS);
    case pim::ui::RepeatChoice::Other:
      return tr(STR_PIM_REPEAT_OTHER);
    default:
      return tr(STR_PIM_REPEAT_NONE);
  }
}

void PimRecordScreen::repeatText(const pim::PString& rule, const uint32_t due, char* out, const size_t size) {
  const pim::ui::RepeatChoice choice = pim::ui::repeatChoiceOf(rule, due);
  if (choice == pim::ui::RepeatChoice::Weekdays) {
    pim::ui::weekdaysText(pim::ui::repeatWeekdays(rule, due), pim::ui::kEnglishDateNames.weekdays, out, size);
  } else {
    snprintf(out, size, "%s", repeatLabel(choice));
  }
}

// ---- Pages and labelled lines ----

void PimRecordScreen::registerPages() {
  app.on(kPageAction, &PimRecordScreen::onPageEvent, this);
  // Back from a followed link returns to the page it was on (spec
  // "Following a link and coming back"); the anchor's time holds the page.
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  if (!history.empty() && history.top().item == item) {
    viewPage = static_cast<uint16_t>(std::clamp<int64_t>(history.top().anchor.time, 0, UINT16_MAX));
  }
}

bool PimRecordScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action != pim::ui::ButtonAction::Previous && action != pim::ui::ButtonAction::Next) return false;
  turnPage(action == pim::ui::ButtonAction::Next ? 1 : -1);
  return true;
}

bool PimRecordScreen::turnPage(const int delta) {
  {
    RenderLock lock;
    // A reload may have left fewer pages: start from the one shown.
    const int next = std::min<int>(viewPage, pageCount - 1) + delta;
    if (next < 0 || next >= pageCount) return false;
    viewPage = static_cast<uint16_t>(next);
  }
  clearWordSelection();
  pim::ui::ScrollAnchor anchor;
  anchor.time = viewPage;
  // Opened over Share, the history's top is another screen's.
  if (!isOpenedOver() && !PIM_SERVICE.history().empty()) PIM_SERVICE.history().setAnchor(anchor);
  requestUpdate();
  return true;
}

void PimRecordScreen::onPageEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<PimRecordScreen*>(user);
  self->app.clearTapFlash();
  self->turnPage(event.value);
}

uint16_t PimRecordScreen::layoutPages(const pim::ui::ViewBlock* blocks, const size_t count, const fui::Rect content,
                                      const int16_t headHeight, const uint8_t headTaps, uint16_t* starts,
                                      uint16_t& pages) {
  const auto height = static_cast<int16_t>(content.height - kViewTop);
  pages = pim::ui::pageBlocks(blocks, count, static_cast<int16_t>(height - headHeight), height, headTaps,
                              kContentTaps, starts);
  if (pages > 1) {  // room for the arrows at the bottom: their height and 2 tap areas
    const auto arrows = static_cast<int16_t>(pim::ui::kMinTouchSize);
    pages = pim::ui::pageBlocks(blocks, count, static_cast<int16_t>(height - headHeight - arrows),
                                static_cast<int16_t>(height - arrows), headTaps, kContentTaps - 2, starts);
  }
  pageCount = pages;
  return std::min<uint16_t>(viewPage, static_cast<uint16_t>(pages - 1));
}

void PimRecordScreen::drawPageArrows(UiScreen& screen, const fui::Rect content, const uint16_t shown,
                                     const uint16_t pages) {
  if (pages <= 1) return;
  constexpr int16_t kArrowWidth = 64;
  auto& target = screen.target();
  fui::TextStyle pageStyle = screen.theme().smallText;
  const int16_t smallHeight = target.lineHeight(pageStyle.font);
  const auto size = static_cast<int16_t>(pim::ui::kMinTouchSize);
  const auto top = static_cast<int16_t>(content.y + content.height - size);
  const auto left = static_cast<int16_t>(content.x + kViewSide);
  const auto right = static_cast<int16_t>(content.x + content.width - kViewSide);
  char where[12];
  snprintf(where, sizeof(where), "%u/%u", static_cast<unsigned>(shown + 1), static_cast<unsigned>(pages));
  pageStyle.align = fui::TextAlign::Right;
  target.text(fui::Rect{left, static_cast<int16_t>(top + (size - smallHeight) / 2),
                        static_cast<int16_t>(right - 2 * kArrowWidth - kViewGap - left), smallHeight},
              where, pageStyle);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  for (int d = -1; d <= 1; d += 2) {
    const fui::Rect cell{static_cast<int16_t>(d < 0 ? right - 2 * kArrowWidth : right - kArrowWidth), top, kArrowWidth,
                         size};
    const auto cx = static_cast<int16_t>(cell.x + cell.width / 2);
    const auto cy = static_cast<int16_t>(cell.y + cell.height / 2);
    constexpr int16_t kHalf = 12;
    if (d < 0) {
      target.triangle(fui::Point{cx, static_cast<int16_t>(cy - kHalf / 2 - 2)},
                      fui::Point{static_cast<int16_t>(cx - kHalf), static_cast<int16_t>(cy + kHalf / 2)},
                      fui::Point{static_cast<int16_t>(cx + kHalf), static_cast<int16_t>(cy + kHalf / 2)}, ink);
    } else {
      target.triangle(fui::Point{static_cast<int16_t>(cx - kHalf), static_cast<int16_t>(cy - kHalf / 2)},
                      fui::Point{static_cast<int16_t>(cx + kHalf), static_cast<int16_t>(cy - kHalf / 2)},
                      fui::Point{cx, static_cast<int16_t>(cy + kHalf / 2 + 2)}, ink);
    }
    const bool can = d < 0 ? shown > 0 : shown + 1 < pages;
    if (can) {
      screen.frame().hit(cell, kPageAction, static_cast<int16_t>(d), fui::InputTouch);
    } else {
      greyOut(cell);
    }
  }
}

void PimRecordScreen::drawLabelled(UiScreen& screen, const fui::Rect row, const char* label, const char* value) {
  auto& target = screen.target();
  const fui::TextStyle body = screen.theme().bodyText;
  const fui::TextStyle small = screen.theme().smallText;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t smallHeight = target.lineHeight(small.font);
  const auto left = static_cast<int16_t>(row.x + kViewSide);
  const auto valueX = static_cast<int16_t>(left + kLabelWidth);
  const auto valueWidth = static_cast<int16_t>(row.x + row.width - kViewSide - valueX);
  if (label[0] != '\0') {
    char text[48];
    snprintf(text, sizeof(text), "%s:", label);
    // On the value's baseline: small text, lower in the line.
    target.text(fui::Rect{left, static_cast<int16_t>(row.y + bodyHeight - smallHeight), kLabelWidth, smallHeight},
                text, small);
  }
  const fui::Rect valueRect{valueX, row.y, valueWidth, bodyHeight};
  target.text(valueRect, value, body);
  addWordSpan(valueRect, value, strlen(value), body);
}

namespace {
constexpr uint32_t kMoreLine = UINT32_MAX;  // noteLines' start for the "..." line

// FNV-1a: an edit that keeps the note's length still wraps again.
uint32_t textHash(const pim::PString& text) {
  uint32_t hash = 2166136261u;
  for (const char c : text) hash = (hash ^ static_cast<uint8_t>(c)) * 16777619u;
  return hash;
}
}  // namespace

void PimRecordScreen::wrapNotes(UiScreen& screen, const pim::PString& text, const int16_t width) {
  const uint32_t hash = textHash(text);
  if (text.size() == wrappedSize && width == wrappedWidth && hash == wrappedHash) return;
  wrappedSize = text.size();
  wrappedWidth = width;
  wrappedHash = hash;
  const auto& target = screen.target();
  const fui::TextStyle small = screen.theme().smallText;
  const bool whole = pim::ui::wrapLines(text.c_str(), text.size(), width,
                     [&](const char* start, const size_t length) {
                       char line[200];
                       if (length >= sizeof(line)) return static_cast<int>(INT16_MAX);  // too long to be one line
                       std::copy(start, start + length, line);
                       line[length] = '\0';
                       return static_cast<int>(target.measureText(small.font, line, small).width);
                     },
                     kMaxNoteLines, noteLines);
  if (!whole) noteLines.push_back(pim::ui::TextLine{kMoreLine, 0});  // more than the view keeps
}

void PimRecordScreen::drawNoteLine(UiScreen& screen, const fui::Rect row, const pim::PString& text,
                                   const size_t line) {
  if (line >= noteLines.size()) return;
  const pim::ui::TextLine& at = noteLines[line];
  const fui::Rect box{static_cast<int16_t>(row.x + kViewSide), row.y, static_cast<int16_t>(row.width - 2 * kViewSide),
                      row.height};
  if (at.start == kMoreLine) {
    screen.target().text(box, "...", screen.theme().smallText);
    return;
  }
  char shown[200];
  const size_t length = std::min<size_t>(at.length, sizeof(shown) - 1);
  std::copy(text.c_str() + at.start, text.c_str() + at.start + length, shown);
  shown[length] = '\0';
  screen.target().text(box, shown, screen.theme().smallText);
  addWordSpan(box, shown, length, screen.theme().smallText, SpanGroup::Notes);
}

// ---- Selecting text ----

namespace {
constexpr char kEllipsis[] = "\xe2\x80\xa6";  // what GfxRenderer::truncatedText() ends a cut text with
}  // namespace

void PimRecordScreen::addWordSpan(const int16_t x, const int16_t y, const int16_t height, const char* text,
                                  const size_t length, const int fontId, const EpdFontFamily::Style style,
                                  const SpanGroup group) {
  SpanDraw draw;
  draw.fontId = fontId;
  draw.style = static_cast<uint8_t>(style);
  draw.x = x;
  addSpan(draw, y, height, text, length, group);
}

void PimRecordScreen::addWordSpan(const fui::Rect rect, const char* text, const size_t length,
                                  const fui::TextStyle& style, const SpanGroup group) {
  SpanDraw draw;
  draw.uiStyle = style;
  draw.ui = true;
  draw.x = rect.x;
  draw.maxWidth = rect.width;  // the UI target cuts the text to its rect
  addSpan(draw, rect.y, rect.height, text, length, group);
}

void PimRecordScreen::addSpan(const SpanDraw& draw, const int16_t y, const int16_t height, const char* text,
                              size_t length, const SpanGroup group) {
  if (!spansOpen) {  // the first span of this drawing: the last drawing's go
    spans.clear();
    spanDraws.clear();
    spanText.clear();
    spansOpen = true;
    lastGroup = SpanGroup::Own;
  }
  length = pim::ui::utf8Cut(text, length, kSpanMax);  // past this, a line runs off the screen
  if (length == 0) return;
  char shown[kSpanMax + 1];
  std::copy(text, text + length, shown);
  shown[length] = '\0';
  const int width = draw.ui ? makeUiTarget(renderer).measureText(draw.uiStyle.font, shown, draw.uiStyle).width
                            : renderer.getTextWidth(draw.fontId, shown, static_cast<EpdFontFamily::Style>(draw.style));
  pim::ui::SelectSpan span;
  span.offset = static_cast<uint32_t>(spanText.size());
  span.length = static_cast<uint16_t>(length);
  span.x = draw.x;
  span.width = static_cast<int16_t>(std::min<int>(width, draw.maxWidth));
  const bool continues = !spans.empty() && group != SpanGroup::Own && group == lastGroup;
  span.block = continues ? spans.back().block : static_cast<uint16_t>(spans.empty() ? 0 : spans.back().block + 1);
  span.y = y;
  span.height = height;
  lastGroup = group;
  spanText.append(text, length);
  spans.push_back(span);
  spanDraws.push_back(draw);
}

void PimRecordScreen::drawViewTitle(const int fontId, const int16_t x, const int16_t y, const int16_t width,
                                    const char* title) {
  const std::string shown = renderer.truncatedText(fontId, title, width, EpdFontFamily::BOLD);
  renderer.drawText(fontId, x, y, shown.c_str(), true, EpdFontFamily::BOLD);
  // A cut title ends in "…", which is not the title's text.
  size_t length = shown.size();
  if (shown != title && length >= sizeof(kEllipsis) - 1 &&
      shown.compare(length - (sizeof(kEllipsis) - 1), sizeof(kEllipsis) - 1, kEllipsis) == 0) {
    length -= sizeof(kEllipsis) - 1;
  }
  addWordSpan(x, y, static_cast<int16_t>(renderer.getLineHeight(fontId)), shown.c_str(), length, fontId,
              EpdFontFamily::BOLD);
}

int PimRecordScreen::spanWidth(const size_t i, const char* text, const fui::DrawTarget& target) const {
  const SpanDraw& draw = spanDraws[i];
  if (draw.ui) return target.measureText(draw.uiStyle.font, text, draw.uiStyle).width;
  return renderer.getTextWidth(draw.fontId, text, static_cast<EpdFontFamily::Style>(draw.style));
}

template <typename Visit>
void PimRecordScreen::forEachChar(const size_t i, const fui::DrawTarget& target, Visit visit) const {
  const pim::ui::SelectSpan& span = spans[i];
  const SpanDraw& draw = spanDraws[i];
  char line[kSpanMax + 1];
  std::copy(spanText.data() + span.offset, spanText.data() + span.offset + span.length, line);
  line[span.length] = '\0';
  int limit = spanWidth(i, line, target);
  if (limit > draw.maxWidth) limit = draw.maxWidth - spanWidth(i, kEllipsis, target);
  int left = 0;
  for (size_t next = 0; next < span.length;) {
    const size_t at = next;
    ++next;
    while (next < span.length && (static_cast<uint8_t>(line[next]) & 0xC0) == 0x80) ++next;
    const char kept = line[next];
    line[next] = '\0';
    const int right = spanWidth(i, line, target);
    line[next] = kept;
    if (right > limit) return;  // cut off
    if (!visit(at, next, draw.x + left, draw.x + right)) return;
    left = right;
  }
}

uint32_t PimRecordScreen::spanByteAt(const size_t i, const int x, const fui::DrawTarget& target) const {
  uint32_t pos = 0;
  forEachChar(i, target, [&](const size_t at, const size_t next, const int left, const int right) {
    if (x < (left + right) / 2) {
      pos = static_cast<uint32_t>(at);
      return false;
    }
    pos = static_cast<uint32_t>(next);
    return true;
  });
  return spans[i].offset + pos;
}

bool PimRecordScreen::onLongPressAt(const int16_t x, const int16_t y) {
  dragging = false;  // a long press ends any contact
  if (!found) return false;
  const fui::GfxRendererTarget target = makeUiTarget(renderer);
  bool picked = false;
  {
    RenderLock lock;  // the spans are the render task's
    for (size_t i = 0; i < spans.size(); ++i) {
      const pim::ui::SelectSpan& span = spans[i];
      if (y < span.y || y >= span.y + span.height || x < spanDraws[i].x) continue;
      // The character under the finger, and where the shown text ends.
      size_t pos = SIZE_MAX;
      size_t shownEnd = 0;
      forEachChar(i, target, [&](const size_t at, const size_t next, int, const int right) {
        shownEnd = next;
        if (pos == SIZE_MAX && right > x) pos = at;
        return true;
      });
      if (pos == SIZE_MAX) continue;
      pim::ui::ViewSelection grown = selection;
      if (!pim::ui::pressWord(spanText.data(), spans.data(), spans.size(), i, static_cast<uint32_t>(pos), grown)) {
        continue;
      }
      // A word running into a "...": only its shown part.
      const uint32_t limit = span.offset + static_cast<uint32_t>(shownEnd);
      if (grown.end > limit && grown.start < limit && grown.end <= span.offset + span.length) grown.end = limit;
      selection = grown;
      pim::ui::selectionText(spanText.data(), spans.data(), spans.size(), selection, selectedWord);
      hasDictionary = SETTINGS.dictionaryName[0] != '\0';
      picked = true;
      break;
    }
  }
  if (!picked) {
    if (!selection.active) return false;
    clearWordSelection();  // not on a word: like a tap, it only ends the selection
    return true;
  }
  app.clearTapFlash();
  requestUpdate();
  return true;
}

// Owner, 2026-12-15: while text is selected, a tap on the content only ends
// the selection; the handles drag; the action bar and the strip work as ever.
bool PimRecordScreen::takeTouch(const fui::InputSnapshot& snap) {
  if (snap.longPress) {  // onLongPressAt(); the contact has ended
    dragging = false;
    return false;
  }
  if (dragging) {
    if (snap.touchHeld) {
      const fui::GfxRendererTarget target = makeUiTarget(renderer);
      {
        RenderLock lock;
        const size_t i = pim::ui::blockSpanAt(spans.data(), spans.size(), selection.block, snap.touchX,
                                              static_cast<int16_t>(snap.touchY - pim_text::kHandleReach));
        if (i == SIZE_MAX) return true;
        const uint32_t to = spanByteAt(i, snap.touchX, target);
        const uint32_t before = selection.start;
        const uint32_t after = selection.end;
        dragStart = pim::ui::moveSelectionEnd(selection, dragStart, to);
        if (selection.start == before && selection.end == after) return true;
        pim::ui::selectionText(spanText.data(), spans.data(), spans.size(), selection, selectedWord);
      }
      requestUpdate();
      return true;
    }
    if (snap.touchReleased) dragging = false;
    return true;
  }
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  const fui::Rect content{frame.content.x, frame.content.y, frame.content.width, frame.content.height};
  const bool inContent = snap.touchX >= content.x && snap.touchX < content.right() && snap.touchY >= content.y &&
                         snap.touchY < content.bottom();
  if (snap.touchPressed) {
    {
      RenderLock lock;
      for (int end = 0; end < 2; ++end) {
        const HandlePlace& place = handles[end];
        if (place.shown && pim_text::onSelectionHandle(place.x, place.y, place.height, end == 0, contentArea(),
                                                       snap.touchX, snap.touchY)) {
          dragging = true;
          dragStart = end == 0;
          return true;
        }
      }
    }
    return inContent;  // no press flash on a control the tap won't reach
  }
  if (snap.touchReleased && inContent) {
    app.clearTapFlash();
    clearWordSelection();
    return true;
  }
  return false;
}

void PimRecordScreen::clearWordSelection() {
  dragging = false;
  if (!selection.active) return;
  {
    RenderLock lock;
    selection.active = false;
    selectedWord.clear();
  }
  requestUpdate();
}

bool PimRecordScreen::onBack() {
  if (!selection.active) return false;
  clearWordSelection();
  return true;
}

bool PimRecordScreen::backEnabled() const { return selection.active || PimScreen::backEnabled(); }

// The content band, where the handles stay.
Rect PimRecordScreen::contentArea() const {
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  return Rect{frame.content.x, frame.content.y, frame.content.width, frame.content.height};
}

// The selection marked as in a book (owner, 2026-12-18): a light grey band
// over each line's selected characters, keeping their ink; then a handle at
// each end.
void PimRecordScreen::renderOverlay() {
  if (!spansOpen) {  // nothing was drawn to pick from
    spans.clear();
    spanDraws.clear();
    spanText.clear();
  }
  spansOpen = false;
  handles[0].shown = false;
  handles[1].shown = false;
  if (!selection.active) return;
  fui::GfxRendererTarget target = makeUiTarget(renderer);
  // The shown part of span i's selection: its bytes and screen edges.
  const auto shownPart = [&](const size_t i, uint16_t& from, size_t& to, int& left, int& right) {
    uint16_t end = 0;
    if (!pim::ui::selectedPart(selection, spans[i], from, end)) return false;
    left = INT16_MAX;
    right = INT16_MIN;
    to = from;
    forEachChar(i, target, [&](const size_t at, const size_t next, const int charLeft, const int charRight) {
      if (at >= from && next <= end) {
        left = std::min(left, charLeft);
        right = std::max(right, charRight);
        to = next;
      }
      return next < end;
    });
    return left < right;
  };
  // One grey band a line, from its first selected character to its last,
  // the spaces between pieces included.
  for (size_t i = 0; i < spans.size();) {
    const int16_t lineY = spans[i].y;
    int bandLeft = INT16_MAX;
    int bandRight = INT16_MIN;
    int16_t bandHeight = 0;
    size_t next = i;
    for (; next < spans.size() && spans[next].y == lineY; ++next) {
      uint16_t from = 0;
      size_t to = 0;
      int left = 0;
      int right = 0;
      if (!shownPart(next, from, to, left, right)) continue;
      bandLeft = std::min(bandLeft, left);
      bandRight = std::max(bandRight, right);
      bandHeight = std::max(bandHeight, spans[next].height);
      // The block's spans come in reading order: the first part starts it, the last ends it.
      if (!handles[0].shown) handles[0] = HandlePlace{static_cast<int16_t>(left), lineY, spans[next].height, true};
      handles[1] = HandlePlace{static_cast<int16_t>(right), lineY, spans[next].height, true};
    }
    if (bandLeft < bandRight) pim_text::markSelection(renderer, bandLeft, lineY, bandRight - bandLeft, bandHeight);
    i = next;
  }
  for (const HandlePlace& place : handles) {
    if (place.shown) {
      pim_text::drawSelectionHandle(renderer, place.x, place.y, place.height, &place == &handles[0], contentArea());
    }
  }
}

void PimRecordScreen::selectionAction(const uint8_t index) {
  switch (index) {
    case 0:
      PIM_SERVICE.setClipboard(selectedWord.data(), selectedWord.size());
      return;
    case 1:
      shareSelection();
      return;
    case 2:
      lookUpSelection();
      return;
    default:
      return;
  }
}

void PimRecordScreen::shareSelection() {
  auto share =
      makeUniqueNoThrow<ShareScreen>(renderer, mappedInput, appSlot(), selectedWord, item, recordPrivate());
  if (!share) {
    LOG_ERR("PIM", "OOM: Share");
    showMessage(tr(STR_PIM_SHARE), tr(STR_MEMORY_ERROR));
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(share), [this](const ActivityResult&) { reload(); });  // it may have added here
}

void PimRecordScreen::lookUpSelection() {
  std::string query;
  if (!hasDictionary || !pim::ui::lookupQuery(selectedWord.data(), selectedWord.size(), query)) return;
  auto lookup =
      makeUniqueNoThrow<DictionaryWordSelectActivity>(renderer, mappedInput, nullptr, 0, 0, std::move(query));
  if (!lookup) {
    LOG_ERR("PIM", "OOM: Look Up");
    return;
  }
  if (recordPrivate()) lookup->skipVocabulary();  // owner, 2026-12-15
  app.clearTapFlash();
  startActivityForResult(std::move(lookup), [this](const ActivityResult&) {
    PIM_SERVICE.recheckWordSources();  // a lookup may have built the index suggestions need
    requestUpdate();
  });
}

#endif  // CROSSPDA_PIM
