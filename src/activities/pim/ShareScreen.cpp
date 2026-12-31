#if CROSSPDA_PIM

#include "ShareScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimEventEdit.h>
#include <PimFrameLayout.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>
#include <PimShare.h>
#include <PimStyledDoc.h>

#include <iterator>
#include <memory>

#include "ContactViewScreen.h"
#include "EventViewScreen.h"
#include "LinkSearchScreen.h"
#include "PimEditorActivity.h"
#include "PimService.h"
#include "TaskViewScreen.h"

namespace fui = freeink::ui;

namespace {

constexpr uint8_t kRoles[] = {pim::kRoleNote, pim::kRoleTask, pim::kRoleEvent, pim::kRoleContact};
constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;
constexpr size_t kPreviewMax = 240;  // bytes of the text shown, on up to three lines

const char* roleName(const uint8_t role) {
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

}  // namespace

ShareScreen::ShareScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::AppSlot app,
                         pim::PString text, const pim::RecordId& from, const bool isPrivate)
    : PimScreen("PimShare", renderer, mappedInput, app), text(std::move(text)), from(from), isPrivate(isPrivate) {
  pim::ui::shareOneLine(this->text.data(), this->text.size(), kPreviewMax, preview);
  openOver();  // over the editor, the strip would close it unsaved
}

void ShareScreen::fromBook(pim::PString path, pim::PString book, pim::PString author, pim::PString chapter) {
  bookPath = std::move(path);
  bookTitle = std::move(book);
  bookAuthor = std::move(author);
  bookChapter = std::move(chapter);
}

pim::ui::HighlightSource ShareScreen::bookSource() const {
  pim::ui::HighlightSource source;
  source.path = bookPath.c_str();
  source.book = bookTitle.c_str();
  source.author = bookAuthor.c_str();
  source.chapter = bookChapter.c_str();
  return source;
}

const char* ShareScreen::title() const { return tr(STR_PIM_SHARE); }

void ShareScreen::onEnterScreen() { app.on(kRowAction, &ShareScreen::onRowEvent, this); }

void ShareScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const fui::ThemeTokens& theme = screen.theme();
  // The text, as far as three lines show it.
  fui::TextStyle small = theme.smallText;
  small.maxLines = 3;
  const auto previewHeight = static_cast<int16_t>(3 * screen.target().lineHeight(small.font) + 16);
  const fui::Rect top = screen.takeTop(previewHeight);
  screen.target().text(fui::Rect{static_cast<int16_t>(top.x + 16), static_cast<int16_t>(top.y + 8),
                                 static_cast<int16_t>(top.width - 32), static_cast<int16_t>(top.height - 16)},
                       preview.c_str(), small);

  fui::ListItem items[std::size(kRoles)];
  for (size_t i = 0; i < std::size(kRoles); ++i) {
    items[i].actionValue = static_cast<int16_t>(i);
    items[i].label = roleName(kRoles[i]);
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(std::size(kRoles));
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = theme.bodyText;
  props.rowHeight = kRowHeight;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.list(props);
}

void ShareScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  if (event.value < 0 || static_cast<size_t>(event.value) >= std::size(kRoles)) return;
  static_cast<ShareScreen*>(user)->offer(kRoles[event.value]);
}

void ShareScreen::offer(const uint8_t role) {
  const char* options[] = {tr(STR_PIM_NEW), tr(STR_PIM_ADD_TO)};
  showOptions(roleName(role), options, 2, 0, [this, role](const int choice) {
    if (!PIM_SERVICE.isOpen()) return;
    if (choice == 0) {
      createNew(role);
      return;
    }
    if (choice != 1) return;
    // Any item of the kind but the one shared from; its linked items too.
    auto chosen = std::make_shared<pim::RecordId>();
    auto search = makeUniqueNoThrow<LinkSearchScreen>(renderer, mappedInput, appSlot(), tr(STR_PIM_ADD_TO), from, role,
                                                      chosen, false);
    if (!search) {
      LOG_ERR("PIM", "OOM: share search");
      return;
    }
    app.clearTapFlash();
    startActivityForResult(std::move(search), [this, role, chosen](const ActivityResult&) {
      if (*chosen != pim::RecordId{}) addTo(role, *chosen);
    });
  });
}

void ShareScreen::createNew(const uint8_t role) {
  pim::PimStore& store = PIM_SERVICE.store();
  if (role == pim::kRoleNote && !bookPath.empty()) {
    const pim::ui::ItemSettings& items = PIM_SERVICE.settings().items;
    pim::RecordId note{};
    if (!pim::ui::sendHighlight(store, text.data(), text.size(), bookSource(), items.highlightPerBook,
                                items.highlightNotebook, &note)) {
      LOG_ERR("PIM", "Shared highlight not saved: %u", static_cast<unsigned>(store.lastError()));
      showMessage(tr(STR_PIM_SHARE), tr(STR_PIM_NOT_SAVED));
      return;
    }
    saved(role, note);
    return;
  }
  pim::Item item;
  // A task is in no notebook (tasks-without-notebooks D1).
  if (role != pim::kRoleTask) item.notebook = pim::ui::newItemNotebook(pim::RecordId{}, store);
  item.isPrivate = isPrivate;
  switch (role) {
    case pim::kRoleNote:
      if (!pim::ui::shareNote(text.data(), text.size(), item.title, item.body)) return;
      break;
    case pim::kRoleTask:
      if (!pim::ui::shareTitle(text.data(), text.size(), item.title)) return;
      break;
    case pim::kRoleContact:
      if (!pim::ui::shareName(text.data(), text.size(), item.firstName, item.lastName)) return;
      if (!pim::ui::contactTitle(item, item.title)) return;
      break;
    case pim::kRoleEvent: {
      uint32_t today = 0;
      uint32_t seconds = 0;
      if (PIM_SERVICE.localNow(today, seconds)) {
        createEvent(today);
      } else {  // no clock: the day first
        pickDate(tr(STR_PIM_DATE), 0, [this](const uint32_t date) { createEvent(date); });
      }
      return;
    }
    default:
      return;
  }
  item.roles = role;
  if (!store.createItem(item)) {
    LOG_ERR("PIM", "Shared item not created: %u", static_cast<unsigned>(store.lastError()));
    showMessage(tr(STR_PIM_SHARE), tr(STR_PIM_NOT_SAVED));
    return;
  }
  if (role == pim::kRoleContact) {
    openNew(role, item.id, 0);
  } else {
    saved(role, item.id);
  }
}

// Like New in the Calendar's day view, with no time.
void ShareScreen::createEvent(const uint32_t date) {
  if (!PIM_SERVICE.isOpen() || date == 0) return;
  pim::PimStore& store = PIM_SERVICE.store();
  pim::Item event;
  if (!pim::ui::shareTitle(text.data(), text.size(), event.title)) return;
  event.notebook = pim::ui::newItemNotebook(pim::RecordId{}, store);
  event.isPrivate = isPrivate;
  pim::ui::startEvent(event, date, 0);
  pim::ui::setAllDay(event);
  if (!store.createItem(event)) {
    LOG_ERR("PIM", "Shared event not created: %u", static_cast<unsigned>(store.lastError()));
    showMessage(tr(STR_PIM_SHARE), tr(STR_PIM_NOT_SAVED));
    return;
  }
  openNew(pim::kRoleEvent, event.id, date);
}

void ShareScreen::addTo(const uint8_t role, const pim::RecordId& id) {
  if (!PIM_SERVICE.isOpen()) return;
  pim::PimStore& store = PIM_SERVICE.store();
  pim::Item item;
  if (!store.getItem(id, item) || item.trashedAt) {
    LOG_ERR("PIM", "Add to: item gone");
    showMessage(tr(STR_PIM_SHARE), tr(STR_PIM_NOT_SAVED));
    return;
  }
  const bool added =
      role == pim::kRoleNote && !bookPath.empty()
          ? pim::ui::appendHighlight(item, text.data(), text.size(), bookSource(), pim::ui::kStyledBodyMax)
          : pim::ui::appendShared(item.body, text.data(), text.size(), pim::ui::kStyledBodyMax);
  if (!added) {
    LOG_ERR("PIM", "Add to: no text, or the body is full");
    showMessage(tr(STR_PIM_SHARE), tr(STR_PIM_NOT_SAVED));
    return;
  }
  if (!store.saveItem(item)) {
    LOG_ERR("PIM", "Add to not saved: %u", static_cast<unsigned>(store.lastError()));
    showMessage(tr(STR_PIM_SHARE), tr(STR_PIM_NOT_SAVED));
    return;
  }
  saved(role, id);
}

void ShareScreen::saved(const uint8_t role, const pim::RecordId& id) {
  if (bookPath.empty()) {
    done(role);
  } else {
    openNew(role, id, 0);
  }
}

void ShareScreen::done(const uint8_t role) {
  showMessage(roleName(role), tr(STR_DONE), [this] { finish(); });
}

void ShareScreen::openNew(const uint8_t role, const pim::RecordId& id, const uint32_t date) {
  if (role == pim::kRoleNote) {
    editNote(id);
    return;
  }
  std::unique_ptr<PimScreen> view;
  if (role == pim::kRoleEvent) {
    view = makeUniqueNoThrow<EventViewScreen>(renderer, mappedInput, id, pim::ui::AppSlot::Calendar, date);
  } else if (role == pim::kRoleTask) {
    view = makeUniqueNoThrow<TaskViewScreen>(renderer, mappedInput, id, pim::ui::AppSlot::Tasks);
  } else {
    view = makeUniqueNoThrow<ContactViewScreen>(renderer, mappedInput, id, pim::ui::AppSlot::Contacts);
  }
  if (!view) {  // saved all the same
    LOG_ERR("PIM", "OOM: shared item view");
    done(role);
    return;
  }
  app.clearTapFlash();  // opened over, as this screen is (PimScreen::startActivityForResult)
  startActivityForResult(std::move(view), [this](const ActivityResult&) { finish(); });
}

// The note screen, as NoteViewScreen::edit(), the caret on a new line after
// the shared text. Back keeps the note as saved; OK saves the edit, if any.
void ShareScreen::editNote(const pim::RecordId& id) {
  pim::Item note;
  if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(id, note) || note.trashedAt) {
    done(pim::kRoleNote);
    return;
  }
  auto created = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_EDIT_NOTE),
                                                      std::string(note.body.c_str(), note.body.size()),
                                                      PimEditorActivity::Mode::Note);
  if (!created) {  // saved all the same
    LOG_ERR("PIM", "OOM: shared note editor");
    done(pim::kRoleNote);
    return;
  }
  created->noteTitle(std::string(note.title.c_str(), note.title.size()), false);
  // After a blank line, so what is typed is its own paragraph, not part of the entry.
  created->startAt(static_cast<uint32_t>(note.body.size()), 2);
  // With the keyboard up only a few lines show: start at the shared quote, not
  // just the caret below it (owner, 2026-12-24).
  const size_t quote = pim::ui::lastHighlightStart(note.body);
  if (quote != pim::PString::npos) created->showFrom(static_cast<uint32_t>(quote));
  created->editsItem(id, note.isPrivate);
  std::unique_ptr<Activity> editor = std::move(created);
  app.clearTapFlash();
  startActivityForResult(std::move(editor), [this, id](const ActivityResult& result) {
    if (!result.isCancelled && PIM_SERVICE.isOpen()) {
      pim::Item edited;
      pim::PimStore& store = PIM_SERVICE.store();
      if (store.getItem(id, edited) && !edited.trashedAt) {
        const std::string& out = std::get<KeyboardResult>(result.data).text;
        pim::PString title;
        pim::PString body;
        pim::ui::noteFromScreen(out.c_str(), out.size(), title, body);
        while (!body.empty() && body.back() == '\n') body.pop_back();  // the caret's empty lines, if unused
        if (title != edited.title || body != edited.body) {
          edited.title = std::move(title);
          edited.body = std::move(body);
          if (!store.saveItem(edited)) {
            LOG_ERR("PIM", "Shared note edit not saved: %u", static_cast<unsigned>(store.lastError()));
          }
        }
      }
    }
    finish();
  });
}

#endif  // CROSSPDA_PIM
