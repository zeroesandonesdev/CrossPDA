#if CROSSPDA_PIM

#include "ContactViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include "PimNavigation.h"
#include "PimService.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {

constexpr int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif
uint32_t today() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  return PIM_SERVICE.localNow(date, seconds) ? date : 0;
}

}  // namespace

ContactViewScreen::ContactViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                                     const pim::ui::AppSlot app)
    : PimRecordScreen("PimContactView", renderer, mappedInput, app, item) {}

const char* ContactViewScreen::title() const { return tr(STR_PIM_CONTACTS); }

void ContactViewScreen::onEnterScreen() {
  app.on(kFieldAction, &ContactViewScreen::onEvent, this);
  registerLinked();
  registerPages();
  load();
}

void ContactViewScreen::load() {
  pim::Item contact;
  const bool ok = PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, contact) && !contact.trashedAt &&
                  (contact.roles & pim::kRoleContact);
  pim::PVector<pim::ui::ContactLine> shownLines;
  pim::PString labels[4];
  if (ok) {
    pim::ui::contactLines(contact, PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames, shownLines,
                          true);
    customLabelTexts(labels);  // all four: editing lists them
  }
  notebook = contact.notebook;
  loadLinked();
  {
    RenderLock lock;
    found = ok;
    name.swap(contact.title);
    lines.swap(shownLines);
    notes.swap(contact.body);
    for (int i = 0; i < 4; ++i) customLabels[i].swap(labels[i]);
    drawn = false;
  }
  requestUpdate();
}

// Spec "Record action bar": a new item of the app the contact was opened
// from, in its notebook.
void ContactViewScreen::onNew() {
  if (!PIM_SERVICE.isOpen() || !found) return;
  const pim::RecordId into = pim::ui::newItemNotebook(notebook, PIM_SERVICE.store());
  switch (appSlot()) {
    case pim::ui::AppSlot::Notes:
      newNote(into);
      break;
    case pim::ui::AppSlot::Tasks:
      newTask(into);
      break;
    case pim::ui::AppSlot::Calendar:
      newAppointment(today(), into);
      break;
    default:
      newContact(into, [this](const pim::RecordId& id) {
        PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenContactView, appSlot(), id);
      });
      break;
  }
}

// Every field, empty ones too (design D31), then Link (D40).
void ContactViewScreen::onDetails() {
  if (!found) return;
  DetailsEntry own[kMaxDetails];
  const size_t count = addRoleSettings(pim::kRoleContact, own);
  showDetails(pim::kRoleContact, own, count);
}

void ContactViewScreen::editLine(const int16_t line) {
  if (line == kNameLine) {
    const char* options[] = {contactPartLabel(ContactPart::FirstName), contactPartLabel(ContactPart::LastName),
                             contactPartLabel(ContactPart::Company), contactPartLabel(ContactPart::JobTitle)};
    showOptions(tr(STR_PIM_CONTACTS), options, 4, 0, [this](const int choice) {
      if (choice >= 0 && choice < 4) editContactPart(static_cast<ContactPart>(choice));
    });
    return;
  }
  // The loop task is the only writer of `lines`, so it reads without the lock.
  if (line < 0 || static_cast<size_t>(line) >= lines.size()) return;
  const pim::ui::ContactLine& tapped = lines[line];
  switch (tapped.field) {
    case pim::ui::ContactField::Phone:
      editLabelled(false, tapped.index);
      break;
    case pim::ui::ContactField::Email:
      editLabelled(true, tapped.index);
      break;
    case pim::ui::ContactField::Address:
      editAddress();
      break;
    case pim::ui::ContactField::Birthday:
      editContactDate(true);
      break;
    case pim::ui::ContactField::Anniversary:
      editContactDate(false);
      break;
    case pim::ui::ContactField::Custom:
      editCustomField(tapped.label & 3);
      break;
    case pim::ui::ContactField::Company:
      editContactPart(ContactPart::Company);
      break;
    case pim::ui::ContactField::JobTitle:
      editContactPart(ContactPart::JobTitle);
      break;
    case pim::ui::ContactField::Postcode:
      editPostcode();
      break;
  }
}

void ContactViewScreen::onEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ContactViewScreen*>(user);
  if (!self->drawn || !self->found) return;
  if (event.action == kFieldAction) self->editLine(event.value);
}

const char* ContactViewScreen::lineLabel(const pim::ui::ContactLine& line) const {
  return contactLineLabel(line, customLabels);
}

void ContactViewScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  auto& target = screen.target();
  if (!found) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    target.text(content, tr(STR_PIM_CONTACT_GONE), style);
    return;
  }
  const fui::TextStyle body = screen.theme().bodyText;
  const fui::TextStyle small = screen.theme().smallText;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t smallHeight = target.lineHeight(small.font);
  const auto headingHeight = static_cast<int16_t>(renderer.getLineHeight(kTitleFont));
  const auto left = static_cast<int16_t>(content.x + kViewSide);
  const auto width = static_cast<int16_t>(content.width - 2 * kViewSide);
  // Each tappable line at least the minimum touch height, as in the task view.
  const auto lineStep = static_cast<int16_t>(std::max<int16_t>(bodyHeight, kMinLineHeight) + kViewGap);
  const auto lineInset = static_cast<int16_t>((lineStep - kViewGap - bodyHeight) / 2);

  // Blocks: each field line, then the note lines, then the linked items.
  blocks.clear();
  const size_t fieldCount = lines.size();
  for (size_t i = 0; i < fieldCount; ++i) blocks.push_back(pim::ui::ViewBlock{lineStep, 1});
  wrapNotes(screen, notes, width);
  const size_t notesBlock = blocks.size();
  for (size_t i = 0; i < noteLines.size(); ++i) blocks.push_back(pim::ui::ViewBlock{smallHeight, 0});
  if (!noteLines.empty()) blocks.back().height = static_cast<int16_t>(blocks.back().height + kViewGap);
  const int16_t linkedRows = linkedHeight();
  const size_t linkedBlock = linkedRows > 0 ? blocks.size() : SIZE_MAX;
  if (linkedRows > 0) blocks.push_back(pim::ui::ViewBlock{linkedRows, linkedTaps()});

  const auto headHeight = static_cast<int16_t>(headingHeight + 2 * kViewGap);
  starts.resize(blocks.size() + 1);
  uint16_t pages = 1;
  const uint16_t shown = layoutPages(blocks.data(), blocks.size(), content, headHeight, 1, starts.data(), pages);
  const size_t from = starts[shown];
  const size_t to = shown + 1 < pages ? starts[shown + 1] : blocks.size();

  auto y = static_cast<int16_t>(content.y + kViewTop);
  if (shown == 0) {
    screen.frame().hit(fui::Rect{content.x, y, content.width, headingHeight}, kFieldAction, kNameLine,
                       fui::InputTouch);
    const char* shownName = name.empty() ? tr(STR_PIM_UNTITLED) : name.c_str();
    renderer.drawText(kTitleFont, left, y,
                      renderer.truncatedText(kTitleFont, shownName, width, EpdFontFamily::BOLD).c_str(), true,
                      EpdFontFamily::BOLD);
    y = static_cast<int16_t>(y + headHeight);
  }
  for (size_t i = from; i < to; ++i) {
    if (i < fieldCount) {
      const pim::ui::ContactLine& line = lines[i];
      drawLabelled(screen, fui::Rect{content.x, static_cast<int16_t>(y + lineInset), content.width, bodyHeight},
                   lineLabel(line), line.text.c_str());
      screen.frame().hit(fui::Rect{content.x, y, content.width, lineStep}, kFieldAction, static_cast<int16_t>(i),
                         fui::InputTouch);
    } else if (i == linkedBlock) {
      drawLinked(screen, fui::Rect{content.x, y, content.width, linkedRows});
    } else {
      drawNoteLine(screen, fui::Rect{content.x, y, content.width, smallHeight}, notes, i - notesBlock);
    }
    y = static_cast<int16_t>(y + blocks[i].height);
  }
  drawPageArrows(screen, content, shown, pages);
}

#endif  // CROSSPDA_PIM
