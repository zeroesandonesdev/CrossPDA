#if CROSSPDA_PIM

#include "PimRecordScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimEventEdit.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>
#include <PimTrash.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "LinkSearchScreen.h"
#include "PimEditorActivity.h"
#include "PimListIcons.h"
#include "PimNavigation.h"
#include "PimService.h"
#include "fontIds.h"

namespace fui = freeink::ui;

PimRecordScreen::PimRecordScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput,
                                 const pim::ui::AppSlot app, const pim::RecordId& item)
    : PimScreen(std::move(name), renderer, mappedInput, app), item(item) {}

const char* PimRecordScreen::actionLabel(const uint8_t index) const {
  switch (index) {
    case kNew:
      return tr(STR_PIM_NEW);
    case kDelete:
      return tr(STR_DELETE);
    default:
      return tr(STR_DETAILS);
  }
}

bool PimRecordScreen::actionEnabled(const uint8_t index) const { return found; }

void PimRecordScreen::onAction(const uint8_t index) {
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
  int n = snprintf(message, sizeof(message), tr(STR_PIM_DELETE_TRASH_FORMAT), title);
  const pim::ui::DeleteEffect effect = pim::ui::deleteEffect(store, id);
  if (effect.linked > 0 && n >= 0 && static_cast<size_t>(n) < sizeof(message)) {
    snprintf(message + n, sizeof(message) - n, " ");
    ++n;
    snprintf(message + n, sizeof(message) - n, I18N.get(linkSentence(effect.role, effect.linked > 1)),
             static_cast<unsigned>(effect.linked));
  }
  confirmAction(tr(STR_DELETE), message, tr(STR_DELETE), [this, id] {
    if (!PIM_SERVICE.store().trashItem(id)) {
      LOG_ERR("PIM", "Not moved to Trash");
      return;
    }
    if (!PimNavigation::back(renderer, mappedInput)) PimNavigation::openApp(renderer, mappedInput, appSlot());
  });
}

namespace {

constexpr int16_t kLinkedRowHeight = 44;
constexpr int16_t kSide = 16;
constexpr int16_t kRoleWidth = 92;  // "Contact" in the bold small font
constexpr size_t kMaxListed = 40;   // in the list of all linked items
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
    default:
      return PimNavigation::kScreenNoteView;
  }
}

void PimRecordScreen::registerLinked() { app.on(kLinkedAction, &PimRecordScreen::onLinkedEvent, this); }

void PimRecordScreen::loadLinked() {
  pim::PVector<LinkedRow> rows;
  if (PIM_SERVICE.isOpen()) {
    const pim::PimStore& store = PIM_SERVICE.store();
    const pim::PVector<pim::ui::LinkedItem> items = pim::ui::linkedItems(store, item);
    rows.reserve(items.size());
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
  }  // the old rows are freed after the lock
}

int16_t PimRecordScreen::linkedHeight() const {
  return static_cast<int16_t>(std::min<size_t>(linked.size(), kMaxLinkedRows) * kLinkedRowHeight);
}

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
  for (size_t i = 0; i < rows; ++i) {
    const fui::Rect rect{area.x, static_cast<int16_t>(area.y + i * kLinkedRowHeight), area.width, kLinkedRowHeight};
    const bool moreRow = more && i + 1 == rows;
    target.bitmap(fui::Rect{left, static_cast<int16_t>(rect.y + iconY), static_cast<int16_t>(kLinkMark.width),
                            static_cast<int16_t>(kLinkMark.height)},
                  kLinkMark, fui::BitmapMode::Center);
    const auto titleX = static_cast<int16_t>(moreRow ? textX : textX + kRoleWidth);
    const auto titleWidth = static_cast<int16_t>(area.x + area.width - kSide - titleX);
    char text[48];
    const char* shown = text;
    if (moreRow) {
      // At least 2: the row shows only with more than kMaxLinkedRows items.
      snprintf(text, sizeof(text), tr(STR_PIM_MORE_LINKED_FORMAT), static_cast<unsigned>(linked.size() - i));
    } else {
      target.text(
          fui::Rect{textX, static_cast<int16_t>(rect.y + (kLinkedRowHeight - roleHeight) / 2), kRoleWidth, roleHeight},
          roleLabel(linked[i].role), role);
      shown = linked[i].title.empty() ? tr(STR_PIM_UNTITLED) : linked[i].title.c_str();
    }
    const fui::Rect titleRect{titleX, static_cast<int16_t>(rect.y + (kLinkedRowHeight - bodyHeight) / 2), titleWidth,
                              bodyHeight};
    target.text(titleRect, shown, body);
    // A long press opens Modify link (spec "Linked items are on the view").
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
  // The loop task is the only writer of `linked`, so it reads without the lock.
  if (event.value < 0 || static_cast<size_t>(event.value) >= self->linked.size()) return;
  const LinkedRow& row = self->linked[event.value];
  if (event.longPress) {
    self->modifyLink(row.id, row.role);
  } else {
    self->openLinked(row.id, row.role);
  }
}

// Spec pim-navigation "Following a link": pushed in the current app, so Back returns here.
void PimRecordScreen::openLinked(const pim::RecordId& id, const uint8_t role) {
  if (!PIM_SERVICE.isOpen()) return;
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
  // Short-lived: the popup copies the labels.
  std::vector<std::string> labels;
  std::vector<const char*> options;
  pim::PVector<std::pair<pim::RecordId, uint8_t>> ids;  // and the main role
  labels.reserve(count);
  options.reserve(count);
  ids.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    const LinkedRow& row = linked[i];
    char label[96];
    snprintf(label, sizeof(label), tr(STR_PIM_LINKED_ROW_FORMAT), roleLabel(row.role),
             row.title.empty() ? tr(STR_PIM_UNTITLED) : row.title.c_str());
    labels.emplace_back(label);
    ids.emplace_back(row.id, row.role);
  }
  for (const std::string& label : labels) options.push_back(label.c_str());
  showOptions(tr(STR_PIM_LINKED), options.data(), static_cast<int>(options.size()), 0,
              [this, ids = std::move(ids)](const int choice) {
                if (choice >= 0 && static_cast<size_t>(choice) < ids.size())
                  openLinked(ids[choice].first, ids[choice].second);
              });
}

namespace {

uint32_t todayOrZero() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  return PIM_SERVICE.localNow(date, seconds) ? date : 0;
}

}  // namespace

// Spec "Link offers New and Existing" (design D40).
void PimRecordScreen::showLink() {
  const char* options[] = {tr(STR_PIM_NEW), tr(STR_PIM_EXISTING)};
  showOptions(tr(STR_PIM_LINK), options, 2, 0, [this](const int choice) {
    if (choice == 0) newLinked();
    if (choice == 1) chooseItem(tr(STR_PIM_LINK), 0, [this](const pim::RecordId& chosen) { linkHere(chosen); });
  });
}

// New note, New task or New event: made in the record's notebook, linked to
// it and opened; Back returns here.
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
        newTask(into, pim::RecordId{}, item);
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

// Spec "Removing a link", "Editing a linked item".
void PimRecordScreen::modifyLink(const pim::RecordId& id, const uint8_t role) {
  const char* options[] = {tr(STR_PIM_REMOVE_LINK), tr(STR_PIM_EDIT_LINK)};
  showOptions(tr(STR_PIM_MODIFY_LINK), options, 2, 0, [this, id, role](const int choice) {
    if (choice == 0) {
      if (!PIM_SERVICE.isOpen() || !pim::ui::unlinkItems(PIM_SERVICE.store(), item, id)) {
        LOG_ERR("PIM", "Link not removed");
      }
      reload();
    } else if (choice == 1) {
      openLinked(id, role);  // its view edits each field with a tap
    }
  });
}

void PimRecordScreen::chooseItem(const char* title, const uint8_t roles,
                                 std::function<void(const pim::RecordId&)> onChosen) {
  if (!PIM_SERVICE.isOpen()) return;
  auto chosen = std::make_shared<pim::RecordId>();
  auto search = makeUniqueNoThrow<LinkSearchScreen>(renderer, mappedInput, appSlot(), title, item, roles, chosen);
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
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    std::string text = std::get<KeyboardResult>(result.data).text;
    saveShown([text = std::move(text)](pim::Item& record) {
      return pim::ui::titleFromTyping(text.c_str(), text.size(), record.title);
    });
  });
}

void PimRecordScreen::pickRepeat(const pim::ui::RepeatChoice current,
                                 std::function<void(pim::ui::RepeatChoice)> onPicked) {
  static constexpr pim::ui::RepeatChoice kChoices[] = {
      pim::ui::RepeatChoice::None,        pim::ui::RepeatChoice::Daily,   pim::ui::RepeatChoice::Weekly,
      pim::ui::RepeatChoice::Fortnightly, pim::ui::RepeatChoice::Monthly, pim::ui::RepeatChoice::Yearly,
      pim::ui::RepeatChoice::Other};
  constexpr int kSimple = 6;  // all but Other
  const int count = current == pim::ui::RepeatChoice::Other ? kSimple + 1 : kSimple;
  const char* options[kSimple + 1];
  int shown = 0;
  for (int i = 0; i < count; ++i) {
    options[i] = repeatLabel(kChoices[i]);
    if (kChoices[i] == current) shown = i;
  }
  showOptions(tr(STR_PIM_REPEAT), options, count, shown, [onPicked = std::move(onPicked)](const int choice) {
    if (choice >= 0 && choice < kSimple) onPicked(kChoices[choice]);  // Other: kept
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
    case pim::ui::RepeatChoice::Other:
      return tr(STR_PIM_REPEAT_OTHER);
    default:
      return tr(STR_PIM_REPEAT_NONE);
  }
}

#endif  // CROSSPDA_PIM
