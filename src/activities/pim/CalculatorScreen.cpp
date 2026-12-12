#if CROSSPDA_PIM

#include "CalculatorScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimNotebookPicker.h>

#include <cstring>
#include <memory>

#include "LinkSearchScreen.h"
#include "PimService.h"
#include "activities/RenderLock.h"
#include "fontIds.h"

namespace fui = freeink::ui;
using pim::ui::CalcKey;

namespace {

constexpr int16_t kGap = 6;
constexpr int16_t kColumns = 4;
constexpr int16_t kRows = 6;

struct KeyInfo {
  CalcKey key;
  const char* label;
};

// Row by row, as drawn.
const KeyInfo kKeys[kRows * kColumns] = {
    {CalcKey::MemoryClear, "MC"},
    {CalcKey::MemoryRecall, "MR"},
    {CalcKey::MemorySubtract, "M\xE2\x88\x92"},
    {CalcKey::MemoryAdd, "M+"},
    {CalcKey::Clear, "C"},
    {CalcKey::Backspace, "<"},
    {CalcKey::Percent, "%"},
    {CalcKey::Divide, "\xC3\xB7"},
    {static_cast<CalcKey>(7), "7"},
    {static_cast<CalcKey>(8), "8"},
    {static_cast<CalcKey>(9), "9"},
    {CalcKey::Multiply, "\xC3\x97"},
    {static_cast<CalcKey>(4), "4"},
    {static_cast<CalcKey>(5), "5"},
    {static_cast<CalcKey>(6), "6"},
    {CalcKey::Subtract, "\xE2\x88\x92"},
    {static_cast<CalcKey>(1), "1"},
    {static_cast<CalcKey>(2), "2"},
    {static_cast<CalcKey>(3), "3"},
    {CalcKey::Add, "+"},
    {CalcKey::Sign, "\xC2\xB1"},
    {static_cast<CalcKey>(0), "0"},
    {CalcKey::Point, "."},
    {CalcKey::Equals, "="},
};

// Only digits, '.' and '-' go in the large digits font (it also has ':' and space).
bool digitsFontHas(const char* text) {
  for (const char* c = text; *c != '\0'; ++c) {
    if (!((*c >= '0' && *c <= '9') || *c == '.' || *c == '-')) return false;
  }
  return true;
}

bool sameState(const pim::ui::CalculatorState& a, const pim::ui::CalculatorState& b) {
  return a.memory == b.memory && a.value == b.value;
}

}  // namespace

CalculatorScreen::CalculatorScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimScreen("PimCalculator", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* CalculatorScreen::title() const { return tr(STR_PIM_CALCULATOR); }

void CalculatorScreen::onEnterScreen() {
  app.on(kKeyAction, &CalculatorScreen::onKeyEvent, this);
  pim::PVector<pim::RawField> fields;
  if (PIM_SERVICE.isOpen() && PIM_SERVICE.store().readSettings(pim::ui::kAreaCalculator, fields)) {
    saved = pim::ui::decodeCalculator(fields);
  }
  RenderLock lock;
  calc.restore(saved);
}

void CalculatorScreen::onExit() {
  save();
  PimScreen::onExit();
}

void CalculatorScreen::save() {
  pim::ui::CalculatorState now = calc.state();
  if (sameState(now, saved) || !PIM_SERVICE.isOpen() || !PIM_SERVICE.store().writable()) return;
  now.unknown = saved.unknown;
  if (!PIM_SERVICE.store().writeSettings(pim::ui::kAreaCalculator, pim::ui::encodeCalculator(now))) {
    LOG_ERR("PIM", "Calculator not saved");
    return;
  }
  saved = std::move(now);
}

const char* CalculatorScreen::actionLabel(const uint8_t index) const {
  return index == 0 ? tr(STR_PIM_COPY_TO_NOTE) : "";
}

bool CalculatorScreen::actionEnabled(const uint8_t index) const {
  return index == 0 && !calc.error() && PIM_SERVICE.isOpen() && PIM_SERVICE.store().writable();
}

void CalculatorScreen::onAction(const uint8_t index) {
  if (index == 0) copyToNote();
}

void CalculatorScreen::onKeyEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<CalculatorScreen*>(user);
  if (event.value < 0 || event.value >= kRows * kColumns) return;
  self->press(kKeys[event.value].key);
}

void CalculatorScreen::press(const CalcKey key) {
  // The display shows the press; a flash would stay on the key until the next draw.
  app.clearTapFlash();
  const double memoryBefore = calc.memory();
  {
    RenderLock lock;
    calc.press(key);
    notice = nullptr;
  }
  if (calc.memory() != memoryBefore) save();
  requestUpdate();
}

void CalculatorScreen::copyToNote() {
  if (calc.error() || !PIM_SERVICE.isOpen()) return;
  const char* options[] = {tr(STR_PIM_NEW_NOTE), tr(STR_PIM_EXISTING_NOTE)};
  showOptions(tr(STR_PIM_COPY_TO_NOTE), options, 2, 0, [this](const int choice) {
    if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().writable()) return;
    if (choice == 0) {
      copyToNewNote();
      return;
    }
    if (choice != 1) return;
    auto chosen = std::make_shared<pim::RecordId>();
    // No item to link to: the search lists every note shown.
    auto search = makeUniqueNoThrow<LinkSearchScreen>(renderer, mappedInput, appSlot(), tr(STR_PIM_EXISTING_NOTE),
                                                      pim::RecordId{}, pim::kRoleNote, chosen);
    if (!search) {
      LOG_ERR("PIM", "OOM: note search");
      return;
    }
    app.clearTapFlash();
    startActivityForResult(std::move(search), [this, chosen](const ActivityResult&) {
      if (*chosen != pim::RecordId{}) copyInto(*chosen);
    });
  });
}

bool CalculatorScreen::numberText(char* out, const size_t size) const {
  // The value, not the display: "12." or "-0" being typed never reaches a note.
  return !calc.error() && pim::ui::formatCalcNumber(calc.value(), out, size);
}

void CalculatorScreen::copyToNewNote() {
  char text[pim::ui::kCalcDisplayMax];
  if (!numberText(text, sizeof(text))) return;
  pim::PimStore& store = PIM_SERVICE.store();
  pim::Item note;
  note.roles = pim::kRoleNote;
  note.notebook = pim::ui::newItemNotebook(PIM_SERVICE.currentNotebook(pim::ui::AppSlot::Notes), store);
  note.title.assign(text, std::strlen(text));  // the number is the title; no body repeating it
  if (!store.createItem(note)) {
    LOG_ERR("PIM", "Note not created: %u", static_cast<unsigned>(store.lastError()));
    showMessage(tr(STR_PIM_COPY_TO_NOTE), tr(STR_PIM_NOT_SAVED));
    return;
  }
  {
    RenderLock lock;
    notice = tr(STR_PIM_COPIED_TO_NOTE);
  }
  requestUpdate();
}

void CalculatorScreen::copyInto(const pim::RecordId& id) {
  char text[pim::ui::kCalcDisplayMax];
  if (!numberText(text, sizeof(text)) || !PIM_SERVICE.isOpen()) return;
  pim::PimStore& store = PIM_SERVICE.store();
  // Only a note the search could list: not trashed, not a hidden private one.
  const pim::ItemSummary* summary = store.summary(id);
  if (summary == nullptr || summary->is(pim::ItemSummary::kTrashed) || !(summary->roles & pim::kRoleNote) ||
      store.hiddenPrivate(*summary)) {
    return;
  }
  pim::Item note;
  if (!store.getItem(id, note) || note.trashedAt) return;
  // On a line of its own at the end.
  if (!note.body.empty() && note.body[note.body.size() - 1] != '\n') note.body.push_back('\n');
  note.body.append(text, std::strlen(text));
  if (!store.saveItem(note)) {
    LOG_ERR("PIM", "Note not saved: %u", static_cast<unsigned>(store.lastError()));
    showMessage(tr(STR_PIM_COPY_TO_NOTE), tr(STR_PIM_NOT_SAVED));
    return;
  }
  {
    RenderLock lock;
    notice = tr(STR_PIM_COPIED_TO_NOTE);
  }
  requestUpdate();
}

void CalculatorScreen::drawDisplay(UiScreen& screen, const fui::Rect band) const {
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();
  target.stroke(band, fui::Paint::solid(fui::Color::Black), 2);
  fui::TextStyle small = theme.smallText;
  const int16_t smallLine = target.lineHeight(theme.fontSmall);
  if (calc.memory() != 0) {
    target.text(fui::Rect{static_cast<int16_t>(band.x + kGap * 2), static_cast<int16_t>(band.y + kGap), 40, smallLine},
                "M", small);
  }
  if (notice != nullptr) {
    target.text(fui::Rect{static_cast<int16_t>(band.x + kGap * 2),
                          static_cast<int16_t>(band.bottom() - smallLine - kGap),
                          static_cast<int16_t>(band.width - kGap * 4), smallLine},
                notice, small);
  }
  char text[pim::ui::kCalcDisplayMax];
  calc.display(text, sizeof(text));
  const auto right = static_cast<int16_t>(band.right() - kGap * 3);
  const auto room = static_cast<int16_t>(band.width - kGap * 6);
  if (!calc.error() && digitsFontHas(text)) {
    const int width = renderer.getTextWidth(CLOCK_DIGITS_FONT_ID, text);
    const int height = renderer.getLineHeight(CLOCK_DIGITS_FONT_ID);
    if (width <= room) {
      renderer.drawText(CLOCK_DIGITS_FONT_ID, right - width, band.y + (band.height - height) / 2, text, true);
      return;
    }
  }
  // An error, an exponent or a number too wide for the large digits.
  fui::TextStyle big = theme.titleText;
  big.align = fui::TextAlign::Right;
  const int16_t line = target.lineHeight(theme.fontTitle);
  target.text(fui::Rect{static_cast<int16_t>(right - room), static_cast<int16_t>(band.y + (band.height - line) / 2),
                        room, line},
              calc.error() ? tr(STR_PIM_CALC_ERROR) : text, big);
}

void CalculatorScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const fui::ThemeTokens& theme = screen.theme();
  const auto bandHeight = static_cast<int16_t>(renderer.getLineHeight(CLOCK_DIGITS_FONT_ID) + kGap * 4);
  drawDisplay(screen, fui::Rect{static_cast<int16_t>(content.x + kGap), static_cast<int16_t>(content.y + kGap),
                                static_cast<int16_t>(content.width - kGap * 2), bandHeight});
  const auto top = static_cast<int16_t>(content.y + kGap * 2 + bandHeight);
  const auto keyWidth = static_cast<int16_t>((content.width - (kColumns + 1) * kGap) / kColumns);
  const auto keyHeight = static_cast<int16_t>(
      std::max<int>(pim::ui::kMinTouchSize, (content.bottom() - top - kRows * kGap) / kRows));
  for (int16_t row = 0; row < kRows; ++row) {
    for (int16_t column = 0; column < kColumns; ++column) {
      const auto index = static_cast<int16_t>(row * kColumns + column);
      fui::ButtonProps button;
      button.label = kKeys[index].label;
      button.action = kKeyAction;
      button.value = index;
      button.minTouchSize = pim::ui::kMinTouchSize;
      button.radius = 8;
      button.text.font = theme.fontTitle;
      button.text.align = fui::TextAlign::Center;
      screen.button(button, fui::Rect{static_cast<int16_t>(content.x + kGap + column * (keyWidth + kGap)),
                                      static_cast<int16_t>(top + row * (keyHeight + kGap)), keyWidth, keyHeight});
    }
  }
}

#endif  // CROSSPDA_PIM
