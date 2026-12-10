#if CROSSPDA_PIM

#include "ContactViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimNotebookPicker.h>

#include <algorithm>
#include <cstdio>

#include "PimNavigation.h"
#include "PimService.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kSide = 16;
constexpr int16_t kTop = 12;
constexpr int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif
constexpr int16_t kGap = 8;
constexpr int16_t kLabelWidth = 136;  // "Anniversary", "Home email" in the small font
constexpr int16_t kArrowWidth = 64;
constexpr uint8_t kMaxBlocks = 64;  // field lines drawn; more are left out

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
  app.on(kPageAction, &ContactViewScreen::onEvent, this);
  registerLinked();
  load();
}

void ContactViewScreen::load() {
  pim::Item contact;
  const bool ok = PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, contact) && !contact.trashedAt &&
                  (contact.roles & pim::kRoleContact);
  pim::PString shownSubtitle;
  pim::PVector<pim::ui::ContactLine> shownLines;
  pim::PString labels[4];
  if (ok) {
    pim::ui::contactSubtitle(contact, shownSubtitle);
    pim::ui::contactLines(contact, PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames, shownLines);
    for (int i = 0; i < 4; ++i) {
      if (contact.custom[i].empty()) continue;
      labels[i] = PIM_SERVICE.store().customLabel(i);
      if (labels[i].empty()) {
        char text[24];
        snprintf(text, sizeof(text), tr(STR_PIM_CUSTOM_FORMAT), i + 1);
        labels[i] = text;
      }
    }
  }
  notebook = contact.notebook;
  loadLinked();
  {
    RenderLock lock;
    found = ok;
    name.swap(contact.title);
    subtitle.swap(shownSubtitle);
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

// The contact's own fields come with editing (5.3); Link with 6.1.
void ContactViewScreen::onDetails() {
  if (!found) return;
  const char* options[] = {tr(STR_PIM_ADD_NOTE)};
  showOptions(tr(STR_DETAILS), options, 1, 0, [this](const int choice) {
    if (choice == 0) addNote();
  });
}

bool ContactViewScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action != pim::ui::ButtonAction::Previous && action != pim::ui::ButtonAction::Next) return false;
  turnPage(action == pim::ui::ButtonAction::Next ? 1 : -1);
  return true;
}

void ContactViewScreen::turnPage(const int delta) {
  {
    RenderLock lock;
    // A reload may have left fewer pages: start from the one shown.
    const int next = std::min<int>(page, pageCount - 1) + delta;
    if (next < 0 || next >= pageCount) return;
    page = static_cast<uint16_t>(next);
    drawn = false;
  }
  requestUpdate();
}

void ContactViewScreen::onEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ContactViewScreen*>(user);
  if (!self->drawn || !self->found) return;
  if (event.action == kPageAction) {
    self->app.clearTapFlash();
    self->turnPage(event.value);
  }
}

const char* ContactViewScreen::lineLabel(const pim::ui::ContactLine& line) const {
  using pim::ui::ContactField;
  switch (line.field) {
    case ContactField::Phone:
      switch (static_cast<pim::PhoneLabel>(line.label)) {
        case pim::PhoneLabel::Work:
          return tr(STR_PIM_WORK_PHONE);
        case pim::PhoneLabel::Home:
          return tr(STR_PIM_HOME_PHONE);
        case pim::PhoneLabel::Mobile:
          return tr(STR_PIM_MOBILE);
        case pim::PhoneLabel::Main:
          return tr(STR_PIM_MAIN_PHONE);
        case pim::PhoneLabel::Fax:
          return tr(STR_PIM_FAX);
        case pim::PhoneLabel::Pager:
          return tr(STR_PIM_PAGER);
        default:
          return tr(STR_PIM_PHONE);
      }
    case ContactField::Email:
      switch (static_cast<pim::EmailLabel>(line.label)) {
        case pim::EmailLabel::Work:
          return tr(STR_PIM_WORK_EMAIL);
        case pim::EmailLabel::Home:
          return tr(STR_PIM_HOME_EMAIL);
        default:
          return tr(STR_PIM_SOURCE_EMAIL);
      }
    case ContactField::Address:
      return line.continued ? "" : tr(STR_PIM_ADDRESS);
    case ContactField::Birthday:
      return tr(STR_PIM_BIRTHDAY);
    case ContactField::Anniversary:
      return tr(STR_PIM_ANNIVERSARY);
    case ContactField::Custom:
      return customLabels[line.label & 3].c_str();
  }
  return "";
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
  const auto left = static_cast<int16_t>(content.x + kSide);
  const auto width = static_cast<int16_t>(content.width - 2 * kSide);
  const auto lineStep = static_cast<int16_t>(bodyHeight + kGap);

  // Blocks: each field line, then the notes, then the linked items.
  const size_t fieldCount = std::min<size_t>(lines.size(), kMaxBlocks);
  int16_t heights[kMaxBlocks + 2];
  size_t count = 0;
  for (size_t i = 0; i < fieldCount; ++i) heights[count++] = lineStep;
  const size_t notesBlock = notes.empty() ? SIZE_MAX : count;
  if (!notes.empty()) heights[count++] = static_cast<int16_t>(smallHeight * 3 + kGap);
  const int16_t linkedRows = linkedHeight();
  const size_t linkedBlock = linkedRows > 0 ? count : SIZE_MAX;
  if (linkedRows > 0) heights[count++] = linkedRows;

  const auto headHeight =
      static_cast<int16_t>(headingHeight + kGap + (subtitle.empty() ? 0 : bodyHeight + kGap) + kGap);
  const auto pageHeight = static_cast<int16_t>(content.height - kTop);
  uint16_t starts[kMaxBlocks + 3];
  uint16_t pages =
      pim::ui::pageStarts(heights, count, static_cast<int16_t>(pageHeight - headHeight), pageHeight, starts);
  if (pages > 1) {  // room for the arrows at the bottom
    const auto arrowsHeight = static_cast<int16_t>(pim::ui::kMinTouchSize);
    pages = pim::ui::pageStarts(heights, count, static_cast<int16_t>(pageHeight - headHeight - arrowsHeight),
                                static_cast<int16_t>(pageHeight - arrowsHeight), starts);
  }
  pageCount = pages;
  const uint16_t shown = std::min<uint16_t>(page, static_cast<uint16_t>(pages - 1));
  const size_t from = starts[shown];
  const size_t to = shown + 1 < pages ? starts[shown + 1] : count;

  auto y = static_cast<int16_t>(content.y + kTop);
  if (shown == 0) {
    const char* shownName = name.empty() ? tr(STR_PIM_UNTITLED) : name.c_str();
    renderer.drawText(kTitleFont, left, y,
                      renderer.truncatedText(kTitleFont, shownName, width, EpdFontFamily::BOLD).c_str(), true,
                      EpdFontFamily::BOLD);
    y = static_cast<int16_t>(y + headingHeight + kGap);
    if (!subtitle.empty()) {
      target.text(fui::Rect{left, y, width, bodyHeight}, subtitle.c_str(), body);
      y = static_cast<int16_t>(y + bodyHeight + kGap);
    }
    y = static_cast<int16_t>(y + kGap);
  }

  const auto valueX = static_cast<int16_t>(left + kLabelWidth);
  const auto valueWidth = static_cast<int16_t>(width - kLabelWidth);
  for (size_t i = from; i < to; ++i) {
    if (i < fieldCount) {
      const pim::ui::ContactLine& line = lines[i];
      const char* label = lineLabel(line);
      // The label is set on the value's baseline: small text, lower in the line.
      target.text(fui::Rect{left, static_cast<int16_t>(y + bodyHeight - smallHeight), kLabelWidth, smallHeight}, label,
                  small);
      target.text(fui::Rect{valueX, y, valueWidth, bodyHeight}, line.text.c_str(), body);
    } else if (i == notesBlock) {
      fui::TextStyle text = small;
      text.maxLines = 3;
      target.text(fui::Rect{left, y, width, static_cast<int16_t>(smallHeight * 3)}, notes.c_str(), text);
    } else if (i == linkedBlock) {
      drawLinked(screen, fui::Rect{content.x, y, content.width, linkedRows});
    }
    y = static_cast<int16_t>(y + heights[i]);
  }

  if (pages > 1) {
    // Page arrows at the bottom right, and "2/3" beside them (owner, 2026-12-10).
    const auto size = static_cast<int16_t>(pim::ui::kMinTouchSize);
    const auto top = static_cast<int16_t>(content.y + content.height - size);
    const auto right = static_cast<int16_t>(content.x + content.width - kSide);
    char where[12];
    snprintf(where, sizeof(where), "%u/%u", static_cast<unsigned>(shown + 1), static_cast<unsigned>(pages));
    fui::TextStyle pageStyle = small;
    pageStyle.align = fui::TextAlign::Right;
    target.text(fui::Rect{left, static_cast<int16_t>(top + (size - smallHeight) / 2),
                          static_cast<int16_t>(right - 2 * kArrowWidth - kGap - left), smallHeight},
                where, pageStyle);
    const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
    for (int d = -1; d <= 1; d += 2) {
      const fui::Rect cell{static_cast<int16_t>(d < 0 ? right - 2 * kArrowWidth : right - kArrowWidth), top,
                           kArrowWidth, size};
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
}

#endif  // CROSSPDA_PIM
