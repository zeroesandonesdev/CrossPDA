#if CROSSPDA_PIM

#include "PimEditorActivity.h"

#include <I18n.h>
#include <Memory.h>
#include <PimClipboard.h>
#include <PimEmailSuggest.h>
#include <PimNoteEdit.h>
#include <PimShare.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "PimService.h"
#include "PimTextRender.h"
#include "ShareScreen.h"
#include "activities/reader/DictionaryWordSelectActivity.h"
#include "activities/util/KeyboardLayoutSet.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;
using pim::ui::TextFont;
using pim::ui::WrappedLine;

namespace {

// Key sizes as KeyboardEntryActivity.cpp draws them, so both keyboards match.
constexpr fui::ActionId kKeyAction = 1;
constexpr int16_t kNewLineKey = '\n';
constexpr uint8_t kEnterUnits = 4;  // two keys wide, in the SDK's half-key units
constexpr int kSide = 16;
constexpr int kMinGap = 6;
constexpr int kPanelPadding = 4;

// Above the keys (design D11 layout): the format row (Body mode only), then a
// band always kept for the word suggestions or the actions bar.
constexpr int kFormatHeight = 48;
constexpr int kSuggestHeight = 64;
constexpr int kPasteIconWidth = 64;  // the clipboard icon at the bar's right end
// Suggestions are looked up once typing pauses this long, so the card reads
// never delay a key.
constexpr unsigned long kSuggestPauseMs = 250;
// Timed here rather than with MappedInputManager::wasScreenLongPress, which
// cancels the rest of any contact, so it would also eat the keys' long presses.
constexpr unsigned long kLongPressMs = 500;
constexpr int kTouchSlop = 16;  // a touch moving further is not a long press
constexpr int kDragLift = 24;   // a dragged end sits above the finger, so it stays visible
constexpr int kTitleGap = 8;    // Note mode: from the title line to the divider, and on to the body

// The number pads (design D40), constant tables in flash, four keys to a
// row; the Date pad has blanks where the Phone pad has "+" and Space.
constexpr fui::KeyboardKey padKey(const char* label, const int16_t value,
                                  const fui::KeyKind kind = fui::KeyKind::Normal, const uint8_t units = 2) {
  return fui::KeyboardKey{
      label, kind == fui::KeyKind::Normal ? label : nullptr, kind, fui::StateNormal, value, units, true, nullptr};
}
constexpr fui::KeyboardKey kPadDelete = padKey("Del", fui::QWERTY_KEY_BACKSPACE, fui::KeyKind::Delete);
constexpr fui::KeyboardKey kPadBlank{nullptr, nullptr, fui::KeyKind::Disabled, fui::StateNormal, 0, 2, false, nullptr};
constexpr fui::KeyboardKey kPadRow1[] = {padKey("1", '1'), padKey("2", '2'), padKey("3", '3'), kPadDelete};
constexpr fui::KeyboardKey kPhoneRow2[] = {padKey("4", '4'), padKey("5", '5'), padKey("6", '6'), padKey("+", '+')};
constexpr fui::KeyboardKey kPhoneRow3[] = {
    padKey("7", '7'), padKey("8", '8'), padKey("9", '9'),
    // Normal, not KeyKind::Space, which the SDK draws without its label.
    fui::KeyboardKey{"Space", " ", fui::KeyKind::Normal, fui::StateNormal, fui::QWERTY_KEY_SPACE, 2, true, nullptr}};
constexpr fui::KeyboardKey kDateRow2[] = {padKey("4", '4'), padKey("5", '5'), padKey("6", '6'), kPadBlank};
constexpr int16_t kNoYearKey = 0x7E01;  // clear of characters and the QWERTY_KEY_ codes
constexpr int16_t kNoYearKeyIndex = 4 + 3;  // the pad's keys in drawing order: row 2, column 4
constexpr fui::KeyboardKey kDateRow3[] = {padKey("7", '7'), padKey("8", '8'), padKey("9", '9'), kPadBlank};
constexpr fui::KeyboardKey kPadRow4[] = {padKey("0", '0', fui::KeyKind::Normal, 4),
                                         padKey("OK", fui::QWERTY_KEY_ENTER, fui::KeyKind::Ok, 4)};
constexpr const char* kPhoneChars = "0123456789+ ";

int keyGap(const ThemeMetrics& metrics) { return std::max(metrics.keyboardKeySpacing, kMinGap); }

int keysHeight(const ThemeMetrics& metrics, const int rows) {
  return rows * metrics.keyboardKeyHeight + (rows > 1 ? (rows - 1) * keyGap(metrics) : 0) + kPanelPadding * 2;
}

}  // namespace

PimEditorActivity::PimEditorActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string header,
                                     std::string text, const Mode mode, const size_t maxLength, const bool typingAids,
                                     const Field field)
    : Activity("PimEditor", renderer, mappedInput),
      header(std::move(header)),
      mode(mode),
      maxLength(maxLength),
      typingAids(typingAids &&
                 !(mode == Mode::Title && (field == Field::Phone || field == Field::Date))),  // pads: none
      field(mode == Mode::Title ? field : Field::Text),
      text(std::move(text)),
      area(renderer) {}

void PimEditorActivity::onEnter() {
  Activity::onEnter();
  layoutId = keyboard_layouts::startingLayout();
  const uint16_t enabledLayouts = keyboard_layouts::enabled();
  showLangKey = (enabledLayouts & (enabledLayouts - 1)) != 0;
  touchRouter.reset();
  interactionsReady = false;
  if (typingAids && field == Field::Text) PIM_SERVICE.recheckWordSources();
  {
    RenderLock lock;
    if (field == Field::Date) {  // the shown date's digits, laid into the user's pattern
      dateOrder = PIM_SERVICE.settings().appearance.dateOrder;
      // Digits the pad couldn't have typed start it empty; with the No year
      // key, a year-less "03-24" in year-month-day order starts with no year.
      dateCount = pim::ui::startingDateDigits(dateOrder, text.data(), text.size(), noYearKey, dateDigits, noYear);
      fillDateText();
    }
    buildLayer();
    canPaste = PIM_SERVICE.hasClipboard();
    hasDictionary = SETTINGS.dictionaryName[0] != '\0';
    if (hasDoc()) {
      // The body moves to PSRAM; the copy it came in is freed.
      const bool opened = area.doc().open(text.data(), text.size());
      std::string().swap(text);
      if (!opened) {  // too long, or no room: leave the note as it is
        LOG_ERR("PIM", "Editor: body not opened");
        ActivityResult result;
        result.isCancelled = true;
        setResult(std::move(result));
        finish();
        return;
      }
      if (startSet) {
        area.doc().setCaret(area.doc().posAtSource(startOffset));
      } else {
        area.doc().setCaret(pim::ui::DocPos{area.doc().lineCount() - 1, UINT32_MAX});
      }
      if (mode == Mode::Note) {
        text = std::move(titleStart);
        maxLength = std::max(pim::ui::kTitleEditMax, text.size());
        text.reserve(maxLength);
        cursor = text.size();
        rewrap();
        area.showCaret(!inTitle);
      }
      refreshArea();
      if (startEmptyLines > 0) addEmptyLines(startEmptyLines);
      if (showFromSet) {
        area.showFrom(area.doc().posAtSource(showFromOffset).line);
        refreshArea();
      }
    } else {
      text.reserve(maxLength);  // one block for the whole edit, not a copy per doubling
      cursor = text.size();
      rewrap();
    }
  }
  updateTypingAids();
  requestUpdate();
}

const fui::KeyboardLayout& PimEditorActivity::builtinLayer() const {
  if (symbols) return fui::builtinKeyboardLayout(layoutId, shifted, true);
  return fui::builtinKeyboardLayout(layoutId, shifted, false, /*numberRow=*/true, showLangKey);
}

void PimEditorActivity::buildNumberPad() {
  const bool phone = field == Field::Phone;
  layerRows[0] = fui::KeyboardRow{kPadRow1, 4};
  layerRows[1] = fui::KeyboardRow{phone ? kPhoneRow2 : kDateRow2, 4};
  if (!phone && noYearKey) {  // "No year" in the Date pad's first blank; render() shows it held while on
    std::copy(std::begin(kDateRow2), std::end(kDateRow2), dateRow2);
    dateRow2[3] = padKey(tr(STR_PIM_NO_YEAR), kNoYearKey);
    dateRow2[3].output = nullptr;
    layerRows[1] = fui::KeyboardRow{dateRow2, 4};
  }
  layerRows[2] = fui::KeyboardRow{phone ? kPhoneRow3 : kDateRow3, 4};
  // OK greys until the digits make a date.
  std::copy(std::begin(kPadRow4), std::end(kPadRow4), bottomKeys);
  bottomKeys[1].enabled = phone || pim::ui::dateDigitsComplete(dateOrder, dateCount, noYear);
  layerRows[3] = fui::KeyboardRow{bottomKeys, 2};
  layer = fui::KeyboardLayout{layerRows, 4};
}

void PimEditorActivity::buildLayer() {
  if (numberPad()) {
    buildNumberPad();
    return;
  }
  const fui::KeyboardLayout& base = builtinLayer();
  const uint8_t rowCount = std::min<uint8_t>(base.rowCount, fui::KeyboardLayoutBuffer::MAX_ROWS);
  std::copy(base.rows, base.rows + rowCount, layerRows);
  layer = fui::KeyboardLayout{layerRows, rowCount};
  if (rowCount == 0 || mode == Mode::Title) return;  // a title is one line: no Enter
  fui::KeyboardRow& bottom = layerRows[rowCount - 1];
  int spaceAt = -1;
  int okAt = -1;
  for (int i = 0; i < bottom.count; i++) {
    if (bottom.keys[i].value == fui::QWERTY_KEY_SPACE) spaceAt = i;
    if (bottom.keys[i].value == fui::QWERTY_KEY_ENTER) okAt = i;
  }
  if (bottom.count >= kMaxBottomKeys || spaceAt < 0 || okAt < 0 || bottom.keys[spaceAt].widthUnits <= 2) return;
  // Enter goes before OK, taking its width from Space (which keeps at least one key's width).
  const uint8_t enterUnits = std::min<uint8_t>(kEnterUnits, bottom.keys[spaceAt].widthUnits - 2);
  int count = 0;
  for (int i = 0; i < bottom.count; i++) {
    fui::KeyboardKey key = bottom.keys[i];
    if (i == spaceAt) key.widthUnits = static_cast<uint8_t>(key.widthUnits - enterUnits);
    if (i == okAt) {
      bottomKeys[count++] = fui::KeyboardKey{
          tr(STR_PIM_ENTER), "\n", fui::KeyKind::Normal, fui::StateNormal, kNewLineKey, enterUnits, true, nullptr};
    }
    bottomKeys[count++] = key;
  }
  bottom.keys = bottomKeys;
  bottom.count = static_cast<uint8_t>(count);
}

fui::Rect PimEditorActivity::keyboardRect() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect content = UITheme::getContentArea(renderer);
  const int pageHeight = renderer.getScreenHeight();
  const int height = keysHeight(metrics, layer.rowCount);
  const int y =
      pageHeight - metrics.buttonHintsHeight - height - (metrics.verticalSpacing - metrics.keyboardVerticalOffset);
  return fui::Rect{static_cast<int16_t>(content.x), static_cast<int16_t>(y), static_cast<int16_t>(content.width),
                   static_cast<int16_t>(pageHeight - y)};
}

// The bar is always there, as the actions bar uses it.
int PimEditorActivity::suggestTop() const { return keyboardRect().y - kSuggestHeight; }

int PimEditorActivity::formatRowTop() const { return suggestTop() - kFormatHeight; }

PimEditorActivity::Area PimEditorActivity::textArea() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect content = UITheme::getContentArea(renderer);
  const pim_text::RendererMeasure measure(renderer);
  Area a;
  a.left = content.x + kSide;
  a.width = content.width - 2 * kSide;
  a.top = mode == Mode::Note ? titleArea().bottom + 2 * kTitleGap
                             : metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  a.bottom = (hasDoc() ? formatRowTop() : suggestTop()) - metrics.verticalSpacing;
  a.lineHeight = std::max(1, measure.lineHeight(TextFont::Body));
  a.lines = std::max(1, (a.bottom - a.top) / a.lineHeight);
  return a;
}

PimEditorActivity::Area PimEditorActivity::titleArea() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect content = UITheme::getContentArea(renderer);
  const pim_text::RendererMeasure measure(renderer);
  Area a;
  a.left = content.x + kSide;
  a.width = content.width - 2 * kSide;
  a.top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  a.lineHeight = std::max(1, measure.lineHeight(TextFont::Heading2));
  a.bottom = a.top + a.lineHeight;
  a.lines = 1;  // a long title shows the line with the caret
  return a;
}

void PimEditorActivity::setFocus(const bool title) {
  if (mode != Mode::Note || inTitle == title) return;
  inTitle = title;
  pim::ui::StyledDoc& doc = area.doc();
  if (doc.hasSelection()) doc.setCaret(doc.selectionEnd());
  area.showCaret(!title);
  markChanged(titleArea().top);  // both carets change
  refreshArea();
}

void PimEditorActivity::markChanged(const int y) {
  if (y != StyledTextArea::kNothing) changedTop = std::min(changedTop, std::max(0, y));
}

void PimEditorActivity::refreshArea() {
  const Area a = textArea();
  area.setBox(a.left, a.top, a.width, a.bottom - a.top);
  markChanged(area.refresh());
  markChanged(formatRowTop());  // the format row shows the caret's styles, so it is always pushed
  clipMenu = false;             // and the bar below it: any change hides a Paste-only bar
}

void PimEditorActivity::rewrap() {
  const pim_text::RendererMeasure measure(renderer);
  pim::ui::wrapPlainText(text.data(), text.size(), plainArea().width, measure, plainFont(), lines);
  scrollToCursor();
}

void PimEditorActivity::scrollToCursor() {
  const Area a = plainArea();
  if (mode == Mode::Note) markChanged(a.top);
  const auto line = static_cast<uint32_t>(pim::ui::lineOfCursor(lines, cursor));
  if (line < firstLine) firstLine = line;
  if (line >= firstLine + static_cast<uint32_t>(a.lines)) firstLine = line - a.lines + 1;
  const auto lastFirst = static_cast<uint32_t>(std::max<int>(0, static_cast<int>(lines.size()) - a.lines));
  firstLine = std::min(firstLine, lastFirst);
  clipMenu = false;  // every Title mode change comes here: it hides the actions bar
}

bool PimEditorActivity::insert(const char* out) {
  const size_t n = strlen(out);
  if (n == 0) return false;
  RenderLock lock;
  if (!onTitle()) {
    if (!area.doc().type(out, n)) return false;
    refreshArea();
    return true;
  }
  if (maxLength != 0 && text.size() + n > maxLength) return false;
  text.insert(cursor, out, n);
  cursor += n;
  rewrap();
  return true;
}

bool PimEditorActivity::backspace() {
  RenderLock lock;
  if (!onTitle()) {
    if (!area.doc().backspace()) return false;
    refreshArea();
    return true;
  }
  if (field == Field::Date) {
    if (dateCount == 0) return false;
    --dateCount;
    fillDateText();
    buildNumberPad();
    rewrap();
    return true;
  }
  if (cursor == 0) return false;
  const size_t from = pim::ui::previousChar(text.data(), cursor);
  text.erase(from, cursor - from);
  cursor = from;
  rewrap();
  return true;
}

bool PimEditorActivity::enter() {
  if (mode == Mode::Title) return false;
  RenderLock lock;
  if (onTitle()) {  // a title is one line: Enter goes on to the body
    setFocus(false);
    return true;
  }
  if (!area.doc().enter()) return false;
  refreshArea();
  return true;
}

bool PimEditorActivity::moveCursor(const bool right) {
  if (field == Field::Date) return false;  // digits go in at the end only
  RenderLock lock;
  if (!onTitle()) {
    if (!(right ? area.doc().moveRight() : area.doc().moveLeft())) return false;
    refreshArea();
    return true;
  }
  const size_t to =
      right ? pim::ui::nextChar(text.data(), text.size(), cursor) : pim::ui::previousChar(text.data(), cursor);
  if (to == cursor) return false;
  cursor = to;
  scrollToCursor();
  return true;
}

bool PimEditorActivity::moveLine(const int delta) {
  if (field == Field::Date) return false;
  const pim_text::RendererMeasure measure(renderer);
  RenderLock lock;
  if (!onTitle()) {
    if (!area.moveRow(delta)) {
      if (mode != Mode::Note || delta > 0) return false;
      setFocus(true);  // up from the body's first row: the title
      return true;
    }
    refreshArea();
    return true;
  }
  const size_t line = pim::ui::lineOfCursor(lines, cursor);
  const long target = static_cast<long>(line) + delta;
  if (mode == Mode::Note && target >= static_cast<long>(lines.size())) {  // down from the title: the body
    setFocus(false);
    return true;
  }
  if (target < 0 || target >= static_cast<long>(lines.size())) return false;
  const int x = pim::ui::cursorX(text.data(), lines[line], cursor, measure, plainFont());
  cursor = pim::ui::cursorAtX(text.data(), text.size(), lines[target], x, measure, plainFont());
  scrollToCursor();
  return true;
}

void PimEditorActivity::placeCursor(const int x, const int y) {
  if (field == Field::Date) return;
  const Area a = plainArea();
  const pim_text::RendererMeasure measure(renderer);
  RenderLock lock;
  if (!onTitle()) {
    // An empty ruled line below the text: empty lines down to it.
    const int below = area.emptyRowsBelow(y);
    if (below > 0 && addEmptyLines(below)) return;
    area.doc().setCaret(area.posAt(x, y));
    refreshArea();
    return;
  }
  // The gap under the last whole ruled line counts as that line.
  const int row = std::clamp((y - a.top) / a.lineHeight, 0, a.lines - 1);
  const size_t line = std::min<size_t>(firstLine + static_cast<size_t>(row), lines.size() - 1);
  cursor = pim::ui::cursorAtX(text.data(), text.size(), lines[line], x - a.left, measure, plainFont());
  scrollToCursor();
}

bool PimEditorActivity::typeDateDigit(const char digit) {
  RenderLock lock;
  if (!pim::ui::dateDigitFits(dateOrder, dateDigits, dateCount, digit, noYear)) return false;
  dateDigits[dateCount++] = digit;
  fillDateText();
  buildNumberPad();
  rewrap();
  return true;
}

void PimEditorActivity::fillDateText() {
  char filled[pim::ui::kDatePatternSize];
  text.assign(filled, pim::ui::fillDatePattern(dateOrder, dateDigits, dateCount, filled, sizeof(filled), noYear));
  cursor = text.size();
}

bool PimEditorActivity::toggleNoYear() {
  {
    RenderLock lock;
    if (!noYear) {
      dateCount = pim::ui::digitsKeptWithoutYear(dateOrder, dateCount);
      noYear = true;
    } else {
      // Year first: the month and day typed would sit in the year.
      if (dateOrder == pim::ui::DateOrder::YearMonthDay) dateCount = 0;
      noYear = false;
    }
    fillDateText();
    buildNumberPad();
    rewrap();
  }
  // Day and month already typed: that is the whole date.
  if (noYear && pim::ui::dateDigitsComplete(dateOrder, dateCount, true)) {
    setResult(KeyboardResult{text});
    finish();
  }
  return true;
}

bool PimEditorActivity::format(const Format button) {
  RenderLock lock;
  setFocus(false);  // a Note's title: the buttons style the body
  pim::ui::StyledDoc& doc = area.doc();
  bool changed = false;
  switch (button) {
    case Format::Bold:
      changed = doc.styleButton(pim::ui::kStyleBold) != pim::ui::StyleButton::Refused;
      break;
    case Format::Italic:
      changed = doc.styleButton(pim::ui::kStyleItalic) != pim::ui::StyleButton::Refused;
      break;
    case Format::Underline:
      changed = doc.styleButton(pim::ui::kStyleUnderline) != pim::ui::StyleButton::Refused;
      break;
    case Format::Bullets:
      changed = doc.lineButton(pim::ui::LineButton::Bullet);
      break;
    case Format::Checkbox:
      changed = doc.lineButton(pim::ui::LineButton::Checkbox);
      break;
    case Format::Heading:
      changed = doc.lineButton(pim::ui::LineButton::Heading);
      break;
    case Format::Count:
      break;
  }
  if (changed) refreshArea();
  return changed;
}

bool PimEditorActivity::clipBarShown() const { return clipMenu || (!onTitle() && area.doc().hasSelection()); }

bool PimEditorActivity::addEmptyLines(const int count) {
  if (mode == Mode::Title || count <= 0) return false;
  constexpr int kMaxAdded = 40;  // more than any screen holds
  char breaks[kMaxAdded];
  const int n = std::min(count, kMaxAdded);
  std::fill(breaks, breaks + n, '\n');
  pim::ui::StyledDoc& doc = area.doc();
  doc.setCaret(pim::ui::DocPos{doc.lineCount() - 1, UINT32_MAX});
  if (!doc.paste(breaks, static_cast<size_t>(n))) return false;
  refreshArea();
  return true;
}

bool PimEditorActivity::actionText(pim::PString& out, const size_t max) const {
  out.clear();
  if (!onTitle()) {
    if (!area.doc().hasSelection()) return false;
    area.doc().selectedText(out, max);
  } else {
    pim::ui::appendCut(out, text.data(), text.size(), max);
  }
  return !out.empty();
}

bool PimEditorActivity::wordAtCaret(size_t& start, size_t& end) const {
  return pim::ui::wordAt(text.data(), text.size(), cursor, start, end);
}

bool PimEditorActivity::slotOn(const ClipSlot slot) const {
  const bool hasText = !onTitle() ? area.doc().hasSelection() : !text.empty();
  switch (slot) {
    case kCutSlot:
    case kCopySlot:
      return hasText;
    case kPasteSlot:
      return canPaste;
    case kShareSlot:
      if (!itemText || !hasText || numberPad()) return false;
      {
        // Markers or spaces alone have nothing to share. The check reads at
        // most the selection's first 1 KB, so it stays cheap on every draw.
        pim::PString start;
        pim::PString plain;
        return actionText(start, 1024) && pim::ui::shareOneLine(start.data(), start.size(), 8, plain);
      }
    case kLookUpSlot: {
      if (!hasDictionary || !hasText || numberPad()) return false;
      size_t start = 0;
      size_t end = 0;
      return !onTitle() || wordAtCaret(start, end);  // a one-line field: the word at the press
    }
  }
  return false;
}

bool PimEditorActivity::share(pim::PString shared) {
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  const pim::ui::AppSlot slot = history.empty() ? pim::ui::AppSlot::Today : history.top().app;
  auto screen = makeUniqueNoThrow<ShareScreen>(renderer, mappedInput, slot, std::move(shared), sourceItem, privateItem);
  if (!screen) {
    LOG_ERR("PIM", "OOM: Share");
    return false;
  }
  touchRouter.reset();
  startActivityForResult(std::move(screen), [this](const ActivityResult&) {
    {
      RenderLock lock;
      firstDraw = true;  // the whole screen comes back
      clipMenu = false;
    }
    requestUpdate();
  });
  return true;
}

bool PimEditorActivity::lookUp(const char* textToLook, const size_t length) {
  std::string query;
  if (!pim::ui::lookupQuery(textToLook, length, query)) return false;
  // CrossPoint's lookup: opens the dictionary, builds its index if needed and
  // shows the definition; all it holds is freed when it finishes.
  auto lookup =
      makeUniqueNoThrow<DictionaryWordSelectActivity>(renderer, mappedInput, nullptr, 0, 0, std::move(query));
  if (!lookup) {
    LOG_ERR("PIM", "OOM: Look Up");
    return false;
  }
  if (privateItem) lookup->skipVocabulary();
  touchRouter.reset();
  startActivityForResult(std::move(lookup), [this](const ActivityResult&) {
    PIM_SERVICE.recheckWordSources();  // a lookup may have built the index suggestions need
    {
      RenderLock lock;
      firstDraw = true;  // the whole screen comes back
      clipMenu = false;
    }
    requestUpdate();
  });
  return true;
}

bool PimEditorActivity::clipAction(const ClipSlot slot) {
  {
    RenderLock lock;
    if (!slotOn(slot)) return false;
  }
  if (slot == kShareSlot || slot == kLookUpSlot) {
    pim::PString taken;
    if (slot == kLookUpSlot && onTitle()) {
      size_t start = 0;
      size_t end = 0;
      if (!wordAtCaret(start, end)) return false;
      taken.assign(text.data() + start, end - start);
    } else if (!actionText(taken, slot == kLookUpSlot ? 4 * pim::ui::kLookupMax : pim::ui::kClipboardMax)) {
      return false;
    }
    if (slot == kShareSlot) return share(std::move(taken));  // slotOn() checked it has plain text
    return lookUp(taken.data(), taken.size());
  }
  if (onTitle()) {
    if (slot == kCopySlot || slot == kCutSlot) {  // the whole field
      PIM_SERVICE.setClipboard(text.data(), text.size());
      RenderLock lock;
      canPaste = PIM_SERVICE.hasClipboard();
      clipMenu = false;
      if (slot == kCutSlot) {
        if (field == Field::Date) {
          dateCount = 0;
          fillDateText();
          buildNumberPad();
        } else {
          text.clear();
          cursor = 0;
        }
        rewrap();
      }
      return true;
    }
    const pim::PString& clip = PIM_SERVICE.clipboard();
    if (field == Field::Date) {  // the digits, as far as they fit the date
      bool typed = false;
      for (const char c : clip) {
        if (c < '0' || c > '9') continue;
        if (!typeDateDigit(c)) break;
        typed = true;
      }
      return typed;
    }
    pim::PString kept;  // a phone field takes only what its keys type
    if (field == Field::Phone) pim::ui::keepAllowed(clip.data(), clip.size(), kPhoneChars, kept);
    const pim::PString& pasted = field == Field::Phone ? kept : clip;
    RenderLock lock;
    if (!pim::ui::pasteSingleLine(text, cursor, pasted.data(), pasted.size(), maxLength)) return false;
    rewrap();
    return true;
  }
  pim::ui::StyledDoc& doc = area.doc();
  if (slot == kPasteSlot) {
    const pim::PString& clip = PIM_SERVICE.clipboard();
    RenderLock lock;
    if (!doc.paste(clip.data(), clip.size())) return false;
    refreshArea();
    return true;
  }
  pim::PString copied;
  // Cut deletes the whole selection, so it must all fit on the clipboard.
  if (!doc.selectedText(copied, pim::ui::kClipboardMax) && slot == kCutSlot) return false;
  PIM_SERVICE.setClipboard(copied.data(), copied.size());
  RenderLock lock;
  canPaste = PIM_SERVICE.hasClipboard();
  if (slot == kCutSlot) {
    if (!doc.backspace()) return false;  // the delete was refused: the text stays copied
  } else {
    doc.setCaret(doc.selectionEnd());
  }
  refreshArea();
  return true;
}

bool PimEditorActivity::formatOn(const Format button) const {
  const pim::ui::StyledDoc& doc = area.doc();
  switch (button) {
    case Format::Bold:
      return doc.styleShown(pim::ui::kStyleBold);
    case Format::Italic:
      return doc.styleShown(pim::ui::kStyleItalic);
    case Format::Underline:
      return doc.styleShown(pim::ui::kStyleUnderline);
    case Format::Bullets:
      return doc.lineShown(pim::ui::LineButton::Bullet);
    case Format::Checkbox:
      return doc.lineShown(pim::ui::LineButton::Checkbox);
    case Format::Heading:
      return doc.lineShown(pim::ui::LineButton::Heading);
    case Format::Count:
      break;
  }
  return false;
}

void PimEditorActivity::beforeCaret(pim::PString& out) const {
  if (!onTitle()) {
    area.doc().visibleBeforeCaret(out);
  } else {
    out.assign(text.data(), cursor);
  }
}

bool PimEditorActivity::caretInWord() const {
  if (!onTitle()) return area.doc().caretInWord();
  return cursor < text.size() && (pim::ui::isWordChar(text[cursor]) || text[cursor] == '\'');
}

bool PimEditorActivity::refreshSuggestions() {
  suggestionsStale = false;
  pim::PString found[pim::ui::kSuggestions];
  size_t count = 0;
  size_t from = 0;
  if (field == Field::Email) {
    const char* endings[pim::ui::kSuggestions];
    count = pim::ui::suggestEmail(text.data(), cursor, endings, pim::ui::kSuggestions, from);
    for (size_t i = 0; i < count; ++i) found[i] = endings[i];
  } else if (!caretInWord()) {  // none mid-word: a suggestion would leave the word's end behind it
    pim::PString before;
    beforeCaret(before);
    const size_t start = pim::ui::wordStartBefore(before.data(), before.size());
    // Reads the card, so outside the render lock.
    count = PIM_SERVICE.suggest(before.data() + start, before.size() - start, found);
  }
  RenderLock lock;
  bool changed = count != suggestionCount;
  for (size_t i = 0; i < count; ++i) {
    changed = changed || found[i] != suggestions[i];
    suggestions[i] = std::move(found[i]);
  }
  suggestionCount = count;
  suggestFrom = from;
  if (changed) markChanged(suggestTop());
  return changed;
}

void PimEditorActivity::updateTypingAids() {
  if (!typingAids) return;
  suggestionsStale = true;
  typedAt = millis();
  if (field == Field::Email) return;  // no capitals in an address
  pim::PString before;
  beforeCaret(before);
  const bool wantShift =
      PIM_SERVICE.settings().typing.autoCapitalise && !symbols && pim::ui::startsSentence(before.data(), before.size());
  RenderLock lock;
  // Only a shift it turned on is turned off again.
  if (wantShift ? !shifted : (shifted && autoShift)) {
    shifted = wantShift;
    autoShift = wantShift;
    buildLayer();
    markChanged(keyboardRect().y);
  }
}

bool PimEditorActivity::acceptSuggestion(const size_t index) {
  if (index >= suggestionCount) return false;
  {
    RenderLock lock;
    const pim::PString& word = suggestions[index];
    if (!onTitle()) {
      if (!area.doc().acceptSuggestion(word.data(), word.size())) return false;
      refreshArea();
    } else if (field == Field::Email) {
      // "@" or an ending, with no space after it: the address goes on.
      const size_t start = std::min(suggestFrom, cursor);
      if (maxLength != 0 && text.size() - (cursor - start) + word.size() > maxLength) return false;
      text.replace(start, cursor - start, word.c_str(), word.size());
      cursor = start + word.size();
      rewrap();
    } else {
      const size_t start = pim::ui::wordStartBefore(text.data(), cursor);
      if (maxLength != 0 && text.size() - (cursor - start) + word.size() + 1 > maxLength) return false;
      text.replace(start, cursor - start, word.c_str(), word.size());
      text.insert(start + word.size(), 1, ' ');
      cursor = start + word.size() + 1;
      rewrap();
    }
    if (shifted && !autoShift) {  // a word used the shift, as a typed letter would
      shifted = false;
      buildLayer();
    }
  }
  updateTypingAids();
  return true;
}

bool PimEditorActivity::fullStop() {
  if (!typingAids || field != Field::Text || !PIM_SERVICE.settings().typing.doubleSpaceStop) return false;
  if (!onTitle() && area.doc().hasSelection()) return false;  // the space replaces the selection
  pim::PString before;
  beforeCaret(before);
  if (!pim::ui::wantsFullStop(before.data(), before.size()) || !backspace()) return false;
  if (!insert(". ")) insert(" ");  // no room for both: the space is put back
  return true;
}

bool PimEditorActivity::activate(const int16_t value, const bool longPress) {
  switch (value) {
    case fui::QWERTY_KEY_SHIFT: {
      RenderLock lock;
      shifted = !shifted;
      autoShift = false;
      buildLayer();
      return true;
    }
    case fui::QWERTY_KEY_MODE: {
      {
        RenderLock lock;
        symbols = !symbols;
        shifted = false;
        buildLayer();
        // The keyboard's height, and so the lines shown, can change.
        if (hasDoc()) refreshArea();
        if (onTitle()) scrollToCursor();
      }
      updateTypingAids();  // back to letters at a sentence start: shift again
      return true;
    }
    case fui::QWERTY_KEY_LANG: {
      const fui::KeyboardLayoutId nextId = keyboard_layouts::next(layoutId);
      if (nextId == layoutId) return false;
      {
        RenderLock lock;
        layoutId = nextId;
        shifted = false;
        buildLayer();
        if (hasDoc()) refreshArea();
        if (onTitle()) scrollToCursor();
      }
      updateTypingAids();
      return true;
    }
    case fui::QWERTY_KEY_ENTER:  // OK
      if (field == Field::Date && !pim::ui::dateDigitsComplete(dateOrder, dateCount, noYear)) return false;
      if (mode == Mode::Note) {
        const pim::PString& body = area.doc().text();
        std::string out;
        out.reserve(text.size() + 1 + body.size());
        out.append(text).append(1, '\n').append(body.data(), body.size());
        setResult(KeyboardResult{std::move(out)});
      } else if (mode == Mode::Body) {
        const pim::PString& body = area.doc().text();
        setResult(KeyboardResult{std::string(body.data(), body.size())});
      } else {
        setResult(KeyboardResult{text});
      }
      finish();
      return false;
    case fui::QWERTY_KEY_BACKSPACE:
      if (!backspace()) return false;
      updateTypingAids();
      return true;
    case kNoYearKey:
      return noYearKey && field == Field::Date && toggleNoYear();
    case kNewLineKey:
      if (!enter()) return false;
      updateTypingAids();
      return true;
    default: {
      const char* out = longPress ? fui::keyboardAltOutputFor(layer, value) : nullptr;
      if (!out) out = fui::keyboardOutputFor(layer, value);
      if (!out) return false;
      if (field == Field::Date) {
        if (!typeDateDigit(out[0])) return false;
        updateTypingAids();
        return true;
      }
      if (!(strcmp(out, " ") == 0 && fullStop()) && !insert(out)) return false;
      if (shifted && !symbols) {  // shift lets go after one character
        RenderLock lock;
        shifted = false;
        autoShift = false;
        buildLayer();
      }
      updateTypingAids();
      return true;
    }
  }
}

bool PimEditorActivity::touchText(const bool pressedDown, const int downX, const int downY, const bool inContact,
                                  const int heldX, const int heldY) {
  const Area a = textArea();
  if (pressedDown) {
    const Area t = titleArea();
    pressTitle = mode == Mode::Note && downY >= t.top - kTitleGap && downY < a.top;
    touchDown = pressTitle || (downY >= a.top && downY < a.bottom);
    touchX = downX;
    touchY = downY;
    touchAt = millis();
    longPressed = false;
    bool start = false;
    RenderLock lock;
    if (hasDoc() && !pressTitle && !onTitle() && area.handleAt(downX, downY, start)) {
      dragging = true;
      dragStart = start;
      return true;
    }
  }
  if (dragging) {
    if (!inContact) {
      dragging = false;
      touchDown = false;
      return true;
    }
    RenderLock lock;
    pim::ui::StyledDoc& doc = area.doc();
    const pim::ui::DocPos to = area.posAt(heldX, heldY - kDragLift);
    const pim::ui::DocPos fixed = dragStart ? doc.selectionEnd() : doc.selectionStart();
    const pim::ui::DocPos moved = dragStart ? doc.selectionStart() : doc.selectionEnd();
    if (to == moved) return true;
    doc.setSelection(fixed, to);
    dragStart = to < fixed;  // the ends swap when one is dragged past the other
    refreshArea();
    requestUpdate();
    return true;
  }
  if (!touchDown) return false;
  if (!inContact) {
    touchDown = false;
    const bool used = longPressed;  // the lift after a long press is not a tap
    longPressed = false;
    return used;
  }
  if (longPressed) return true;
  if (std::abs(heldX - touchX) > kTouchSlop || std::abs(heldY - touchY) > kTouchSlop) {
    touchDown = false;  // a swipe, not a long press
    return false;
  }
  if (millis() - touchAt < kLongPressMs) return false;
  if (mode == Mode::Title || pressTitle) {
    // The caret goes there, then the actions bar (Cut and Copy take the whole field).
    {
      RenderLock lock;
      setFocus(true);
    }
    placeCursor(touchX, touchY);
    RenderLock lock;
    clipMenu = canPaste || !text.empty();
  } else {
    RenderLock lock;
    setFocus(false);
    area.doc().selectWord(area.posAt(touchX, touchY));
    refreshArea();
    clipMenu = canPaste;  // no word there: Paste alone
  }
  longPressed = true;
  haptic_feedback::touchAction(true);
  requestUpdate();
  return true;
}

void PimEditorActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
    return;
  }

  int tapX = 0;
  int tapY = 0;
  const bool tapped = mappedInput.wasScreenTapped(tapX, tapY);
  int downX = 0;
  int downY = 0;
  const bool pressedDown = mappedInput.wasScreenTouchDown(downX, downY);
  int heldX = 0;
  int heldY = 0;
  const bool inContact = mappedInput.isScreenTouchHeld(heldX, heldY);

  // The press edge itself: wasScreenTouchDown stays true while a tap is held.
  int pressX = 0;
  int pressY = 0;
  const bool pressEdge = mappedInput.wasScreenTouchPressed(pressX, pressY);
  if (typingAids && suggestionsStale && !inContact && !tapped && !pressedDown &&
      millis() - typedAt >= kSuggestPauseMs && refreshSuggestions()) {
    requestUpdate();
  }
  if (touchText(pressEdge, pressX, pressY, inContact, heldX, heldY)) return;

  const Area a = textArea();
  const Area t = titleArea();
  if (mode == Mode::Note && tapped && tapY >= t.top - kTitleGap && tapY < a.top) {
    {
      RenderLock lock;
      setFocus(true);
    }
    placeCursor(tapX, tapY);
    updateTypingAids();
    touchRouter.reset();
    requestUpdate();
    return;
  }
  if (tapped && tapY >= a.top && tapY < a.bottom) {
    {
      RenderLock lock;
      setFocus(false);
    }
    placeCursor(tapX, tapY);
    updateTypingAids();
    touchRouter.reset();
    requestUpdate();
    return;
  }
  const int barTop = suggestTop();
  if (tapped && tapY >= barTop && tapY < barTop + kSuggestHeight && clipBarShown()) {
    const Rect content = UITheme::getContentArea(renderer);
    const int index = std::clamp((tapX - content.x) * kClipSlots / std::max(1, content.width), 0, kClipSlots - 1);
    if (clipAction(static_cast<ClipSlot>(index))) {
      haptic_feedback::touchAction(false);
      updateTypingAids();
      requestUpdate();
    }
    return;
  }
  if (tapped && tapY >= barTop && tapY < barTop + kSuggestHeight && canPaste && tapX >= pasteIconLeft()) {
    if (clipAction(kPasteSlot)) {
      haptic_feedback::touchAction(false);
      updateTypingAids();
      requestUpdate();
    }
    return;
  }
  // A tap before the bar caught up with the typing would pick a word for older text: ignored.
  if (typingAids && tapped && tapY >= barTop && tapY < barTop + kSuggestHeight) {
    if (suggestionsStale) return;
    const Rect content = UITheme::getContentArea(renderer);
    const int count = static_cast<int>(pim::ui::kSuggestions);
    const int width = (canPaste ? pasteIconLeft() : content.x + content.width) - content.x;
    const int index = std::clamp((tapX - content.x) * count / std::max(1, width), 0, count - 1);
    if (acceptSuggestion(static_cast<size_t>(index))) {
      haptic_feedback::touchAction(false);
      requestUpdate();
    }
    return;
  }
  const int formatTop = formatRowTop();
  if (hasDoc() && tapped && tapY >= formatTop && tapY < formatTop + kFormatHeight) {
    const Rect content = UITheme::getContentArea(renderer);
    const int count = static_cast<int>(Format::Count);
    const int index = std::clamp((tapX - content.x) * count / std::max(1, content.width), 0, count - 1);
    if (format(static_cast<Format>(index))) {
      haptic_feedback::touchAction(false);
      requestUpdate();
    }
    return;
  }

  if (interactionsReady) {
    const fui::TouchHoldRouter::Result result =
        touchRouter.update(interactions, pressedDown, static_cast<int16_t>(downX), static_cast<int16_t>(downY), tapped,
                           static_cast<int16_t>(tapX), static_cast<int16_t>(tapY), inContact, millis());
    if (result.event) {
      if (activate(result.event.value, result.event.longPress)) {
        haptic_feedback::touchAction(result.event.longPress);
        RenderLock lock;
        markChanged(keyboardRect().y);
        requestUpdate();
      }
      return;
    }
    if (result.activeChanged) {
      RenderLock lock;
      markChanged(keyboardRect().y);
      requestUpdate();
    }
    if (pressedDown || tapped) return;
  }

  // The buttons move the cursor, which also scrolls a long note.
  bool moved = false;
  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    moved = moveCursor(false);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    moved = moveCursor(true);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    moved = moveLine(-1);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    moved = moveLine(1);
  }
  if (moved) {
    updateTypingAids();
    requestUpdate();
  }
}

void PimEditorActivity::drawFormatRow() const {
  const Rect content = UITheme::getContentArea(renderer);
  const int top = formatRowTop();
  const int count = static_cast<int>(Format::Count);
  const int fontId = pim_text::fontFor(TextFont::Body);
  for (int i = 0; i < count; ++i) {
    const auto button = static_cast<Format>(i);
    const int x = content.x + content.width * i / count;
    const int w = content.width * (i + 1) / count - content.width * i / count;
    const bool on = formatOn(button);
    renderer.drawRect(x + 2, top + 4, w - 4, kFormatHeight - 8, true);
    if (on) renderer.fillRect(x + 2, top + 4, w - 4, kFormatHeight - 8, true);
    const int cx = x + w / 2;
    const int cy = top + kFormatHeight / 2;
    const char* label = nullptr;
    uint8_t style = 0;
    switch (button) {
      case Format::Bold:
        label = tr(STR_PIM_FORMAT_BOLD);
        style = pim::ui::kStyleBold;
        break;
      case Format::Italic:
        label = tr(STR_PIM_FORMAT_ITALIC);
        style = pim::ui::kStyleItalic;
        break;
      case Format::Underline:
        label = tr(STR_PIM_FORMAT_UNDERLINE);
        style = pim::ui::kStyleUnderline;
        break;
      case Format::Bullets:
        label = "\xE2\x80\xA2";  // •
        break;
      case Format::Checkbox:
        renderer.drawRect(cx - 9, cy - 9, 18, 18, 2, !on);
        break;
      case Format::Heading:
        label = tr(STR_PIM_FORMAT_HEADING);
        style = pim::ui::kStyleBold;
        break;
      case Format::Count:
        break;
    }
    if (!label) continue;
    const EpdFontFamily::Style fontStyle = pim_text::fontStyle(style);
    const int textW = renderer.getTextWidth(fontId, label, fontStyle);
    const int textY = cy - renderer.getLineHeight(fontId) / 2;
    renderer.drawText(fontId, cx - textW / 2, textY, label, !on, fontStyle);
    if (style & pim::ui::kStyleUnderline) {
      const int lineY = textY + renderer.getFontAscenderSize(fontId) + 2;
      renderer.drawLine(cx - textW / 2, lineY, cx + textW / 2, lineY, !on);
    }
  }
}

int PimEditorActivity::pasteIconLeft() const {
  const Rect content = UITheme::getContentArea(renderer);
  return content.x + content.width - kPasteIconWidth;
}

void PimEditorActivity::drawPasteIcon(const int left, const int top, const int width) const {
  // A clipboard: the board, its clip and two lines of text.
  constexpr int kBoardW = 24;
  constexpr int kBoardH = 30;
  const int x = left + (width - kBoardW) / 2;
  const int y = top + (kSuggestHeight - kBoardH) / 2;
  renderer.drawRect(x, y + 3, kBoardW, kBoardH - 3, 2, true);
  renderer.fillRect(x + 7, y, kBoardW - 14, 7, true);
  renderer.fillRect(x + 6, y + 14, kBoardW - 12, 2, true);
  renderer.fillRect(x + 6, y + 20, kBoardW - 12, 2, true);
}

void PimEditorActivity::drawSuggestions() const {
  if (!typingAids && !canPaste) return;
  const Rect content = UITheme::getContentArea(renderer);
  const int top = suggestTop();
  renderer.drawLine(content.x, top, content.x + content.width - 1, top, true);
  const int right = canPaste ? pasteIconLeft() : content.x + content.width;
  if (canPaste) {
    renderer.drawLine(right, top + 12, right, top + kSuggestHeight - 12, true);
    drawPasteIcon(right, top, content.x + content.width - right);
  }
  if (!typingAids) return;
  const int width = right - content.x;
  const int count = static_cast<int>(pim::ui::kSuggestions);
  for (int i = 0; i < count; ++i) {
    const int x = content.x + width * i / count;
    const int w = width * (i + 1) / count - width * i / count;
    if (i > 0) renderer.drawLine(x, top + 12, x, top + kSuggestHeight - 12, true);
    if (static_cast<size_t>(i) >= suggestionCount) continue;
    char shown[pim::ui::kWordMax + 4];  // "…" (3 bytes), the word, NUL
    const int fontId = pim_text::fitWord(renderer, suggestions[i].c_str(), w - 8, shown, sizeof(shown));
    const int textW = renderer.getTextWidth(fontId, shown);
    const int textY = top + (kSuggestHeight - renderer.getLineHeight(fontId)) / 2;
    renderer.drawText(fontId, x + (w - textW) / 2, textY, shown);
  }
}

void PimEditorActivity::drawClipBar() const {
  const Rect content = UITheme::getContentArea(renderer);
  const int top = suggestTop();
  const char* labels[kClipSlots] = {tr(STR_PIM_CUT), tr(STR_PIM_COPY), tr(STR_PIM_PASTE), tr(STR_PIM_SHARE),
                                    tr(STR_LOOKUP)};
  renderer.drawLine(content.x, top, content.x + content.width - 1, top, true);
  for (int i = 0; i < kClipSlots; ++i) {
    const auto slot = static_cast<ClipSlot>(i);
    const int x = content.x + content.width * i / kClipSlots;
    const int w = content.width * (i + 1) / kClipSlots - content.width * i / kClipSlots;
    if (i > 0) renderer.drawLine(x, top + 12, x, top + kSuggestHeight - 12, true);
    if (!slotOn(slot)) continue;  // each shows only when it acts
    char shown[32];
    const int labelFont = pim_text::fitWord(renderer, labels[i], w - 6, shown, sizeof(shown));
    const int textW = renderer.getTextWidth(labelFont, shown);
    const int textX = x + (w - textW) / 2;
    const int textY = top + (kSuggestHeight - renderer.getLineHeight(labelFont)) / 2;
    renderer.drawText(labelFont, textX, textY, shown);
  }
}

void PimEditorActivity::drawGuide(const int fontId, const int x, const int y, const char* label) const {
  // Grey: every other pixel of the text cleared, as the date pattern's letters.
  renderer.drawText(fontId, x, y, label);
  const int right = x + renderer.getTextWidth(fontId, label);
  const int bottom = y + renderer.getLineHeight(fontId);
  for (int py = y; py < bottom; ++py) {
    for (int px = x + (py & 1); px < right; px += 2) renderer.drawPixel(px, py, false);
  }
}

void PimEditorActivity::drawNoteTitle() const {
  const Area t = titleArea();
  const Area b = textArea();
  const pim_text::RendererMeasure measure(renderer);
  const int titleFont = pim_text::fontFor(TextFont::Heading2);
  const int caretX = 4;  // the guides start past the caret
  if (text.empty()) {
    drawGuide(titleFont, t.left + caretX, t.top, tr(STR_PIM_TITLE));
  } else if (firstLine < lines.size()) {
    const WrappedLine& line = lines[firstLine];
    char shown[256];
    const size_t n = pim_text::wholeChars(text.data() + line.start, line.end - line.start, sizeof(shown) - 1);
    std::copy(text.data() + line.start, text.data() + line.start + n, shown);
    shown[n] = '\0';
    renderer.drawText(titleFont, t.left, t.top, shown);
  }
  if (inTitle) {
    const int x = text.empty() || firstLine >= lines.size()
                      ? t.left
                      : t.left + std::min(t.width - 2, pim::ui::cursorX(text.data(), lines[firstLine], cursor, measure,
                                                                        TextFont::Heading2));
    renderer.fillRect(x, t.top + 2, 2, t.lineHeight - 4, true);
  }
  // The divider between the two fields.
  const int dividerY = t.bottom + kTitleGap;
  renderer.fillRect(t.left, dividerY, t.width, 2, true);
  if (area.doc().text().empty()) {
    drawGuide(pim_text::fontFor(TextFont::Body), b.left + caretX, b.top, tr(STR_PIM_BODY));
  }
}

void PimEditorActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, header.c_str());

  if (clipBarShown()) {
    drawClipBar();
  } else {
    drawSuggestions();
  }
  if (hasDoc()) {
    if (mode == Mode::Note) drawNoteTitle();
    area.draw();
    drawFormatRow();
  } else {
    // The text, a line at a time, on dotted rules as in the note view.
    const Area a = textArea();
    const pim_text::RendererMeasure measure(renderer);
    const int fontId = pim_text::fontFor(TextFont::Body);
    const size_t cursorLine = pim::ui::lineOfCursor(lines, cursor);
    char shown[256];
    for (int row = 0; row < a.lines; ++row) {
      const int y = a.top + row * a.lineHeight;
      pim_text::drawRule(renderer, a.left, a.width, y + a.lineHeight - 2);
      const size_t index = firstLine + static_cast<size_t>(row);
      if (index >= lines.size()) continue;
      const WrappedLine& line = lines[index];
      const size_t n = pim_text::wholeChars(text.data() + line.start, line.end - line.start, sizeof(shown) - 1);
      std::copy(text.data() + line.start, text.data() + line.start + n, shown);
      shown[n] = '\0';
      renderer.drawText(fontId, a.left, y, shown);
      if (index == cursorLine) {
        // Spaces may hang past the edge; the cursor stays at it.
        const int x =
            a.left + std::min(a.width - 2, pim::ui::cursorX(text.data(), line, cursor, measure, TextFont::Body));
        renderer.fillRect(x, y + 2, 2, a.lineHeight - 4, true);
        // A date field: the pattern's letters still to fill, after the caret,
        // greyed (every other pixel cleared) so they don't read as typed.
        if (field == Field::Date) {
          const char* hint = pim::ui::datePatternRest(dateOrder, noYear, text.size());
          renderer.drawText(fontId, x + 4, y, hint);
          const int hintRight = x + 4 + renderer.getTextWidth(fontId, hint);
          for (int py = y; py < y + a.lineHeight; ++py) {
            for (int px = x + 4 + (py & 1); px < hintRight; px += 2) renderer.drawPixel(px, py, false);
          }
        }
      }
    }
  }

  // The keyboard draws its keys and registers their tap areas.
  const fui::Rect kbRect = keyboardRect();
  const int keysH = keysHeight(metrics, layer.rowCount);
  const fui::Rect keysRect{kbRect.x, static_cast<int16_t>(kbRect.y + (kbRect.height - keysH) / 2), kbRect.width,
                           static_cast<int16_t>(keysH)};
  interactions.beginPublishCycle();
  fui::GfxRendererTarget target(renderer);
  target.setFont(fui::GfxRendererTarget::FONT_SMALL, SMALL_FONT_ID);
  target.setFont(fui::GfxRendererTarget::FONT_BODY, UI_12_FONT_ID);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  fui::Frame<56> frame(target, device, noInput, interactions);
  fui::KeyboardProps props;
  props.layout = &layer;
  props.keyAction = kKeyAction;
  props.okLabel = tr(STR_OK_BUTTON);
  props.modeLabel = symbols ? tr(STR_KEY_MODE_ABC) : tr(STR_KEY_MODE_SYMBOLS);
  props.inputMask = static_cast<uint16_t>(fui::InputTouch | fui::InputLongPress);
  // The SDK draws a key from its interactions and `selectedIndex`, not from
  // KeyboardKey::state, so No year shows held as the selected key.
  props.selectedIndex = numberPad() && noYearKey && noYear ? kNoYearKeyIndex : -1;
  props.labelText.font = layoutId == fui::KeyboardLayoutId::ArabicAr && !symbols ? fui::GfxRendererTarget::FONT_SMALL
                                                                                 : fui::GfxRendererTarget::FONT_BODY;
  props.altText.font = fui::GfxRendererTarget::FONT_SMALL;
  props.gap = props.rowGap = static_cast<int16_t>(keyGap(metrics));
  frame.target().fill(kbRect, props.background);
  props.bottomHitOverflow = static_cast<int16_t>(std::max(0, renderer.getScreenHeight() - keysRect.bottom()));
  fui::keyboard(frame, keysRect, props);
  interactions.publish();
  interactionsReady = true;

  // In Body mode only the band that changed is pushed, when that is known (design D7, D10).
  const int pageHeight = renderer.getScreenHeight();
  if (CROSSPDA_NO_DISPLAY_WINDOW || mode == Mode::Title || firstDraw || changedTop >= pageHeight) {
    renderer.displayBuffer();
  } else {
    renderer.displayWindow(0, changedTop, pageWidth, pageHeight - changedTop);
  }
  firstDraw = false;
  changedTop = INT_MAX;
}

#endif  // CROSSPDA_PIM
