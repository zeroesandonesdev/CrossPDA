#if CROSSPDA_PIM

#include "PimEditorActivity.h"

#include <I18n.h>

#include <algorithm>
#include <cstring>

#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "PimTextRender.h"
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

int keyGap(const ThemeMetrics& metrics) { return std::max(metrics.keyboardKeySpacing, kMinGap); }

int keysHeight(const ThemeMetrics& metrics, const int rows) {
  return rows * metrics.keyboardKeyHeight + (rows > 1 ? (rows - 1) * keyGap(metrics) : 0) + kPanelPadding * 2;
}

}  // namespace

PimEditorActivity::PimEditorActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string title,
                                     std::string text, const size_t maxLength)
    : Activity("PimEditor", renderer, mappedInput),
      title(std::move(title)),
      maxLength(maxLength),
      text(std::move(text)) {}

void PimEditorActivity::onEnter() {
  Activity::onEnter();
  text.reserve(maxLength);  // one block for the whole edit, not a copy per doubling
  layoutId = keyboard_layouts::startingLayout();
  const uint16_t enabledLayouts = keyboard_layouts::enabled();
  showLangKey = (enabledLayouts & (enabledLayouts - 1)) != 0;
  touchRouter.reset();
  interactionsReady = false;
  {
    RenderLock lock;
    buildLayer();
    cursor = text.size();
    rewrap();
  }
  requestUpdate();
}

const fui::KeyboardLayout& PimEditorActivity::builtinLayer() const {
  if (symbols) return fui::builtinKeyboardLayout(layoutId, shifted, true);
  return fui::builtinKeyboardLayout(layoutId, shifted, false, /*numberRow=*/true, showLangKey);
}

void PimEditorActivity::buildLayer() {
  const fui::KeyboardLayout& base = builtinLayer();
  const uint8_t rowCount = std::min<uint8_t>(base.rowCount, fui::KeyboardLayoutBuffer::MAX_ROWS);
  std::copy(base.rows, base.rows + rowCount, layerRows);
  layer = fui::KeyboardLayout{layerRows, rowCount};
  if (rowCount == 0) return;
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
  const int y = pageHeight - metrics.buttonHintsHeight - height - (metrics.verticalSpacing - metrics.keyboardVerticalOffset);
  return fui::Rect{static_cast<int16_t>(content.x), static_cast<int16_t>(y), static_cast<int16_t>(content.width),
                   static_cast<int16_t>(pageHeight - y)};
}

PimEditorActivity::Area PimEditorActivity::textArea() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect content = UITheme::getContentArea(renderer);
  const pim_text::RendererMeasure measure(renderer);
  Area area;
  area.left = content.x + kSide;
  area.width = content.width - 2 * kSide;
  area.top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  area.lineHeight = std::max(1, measure.lineHeight(TextFont::Body));
  area.lines = std::max(1, (keyboardRect().y - metrics.verticalSpacing - area.top) / area.lineHeight);
  return area;
}

void PimEditorActivity::rewrap() {
  const pim_text::RendererMeasure measure(renderer);
  pim::ui::wrapPlainText(text.data(), text.size(), textArea().width, measure, TextFont::Body, lines);
  scrollToCursor();
}

void PimEditorActivity::scrollToCursor() {
  const Area area = textArea();
  const auto line = static_cast<uint32_t>(pim::ui::lineOfCursor(lines, cursor));
  if (line < firstLine) firstLine = line;
  if (line >= firstLine + static_cast<uint32_t>(area.lines)) firstLine = line - area.lines + 1;
  const auto lastFirst = static_cast<uint32_t>(std::max<int>(0, static_cast<int>(lines.size()) - area.lines));
  firstLine = std::min(firstLine, lastFirst);
}

bool PimEditorActivity::insert(const char* out) {
  const size_t n = strlen(out);
  if (n == 0 || (maxLength != 0 && text.size() + n > maxLength)) return false;
  RenderLock lock;
  text.insert(cursor, out, n);
  cursor += n;
  rewrap();
  return true;
}

void PimEditorActivity::backspace() {
  if (cursor == 0) return;
  RenderLock lock;
  const size_t from = pim::ui::previousChar(text.data(), cursor);
  text.erase(from, cursor - from);
  cursor = from;
  rewrap();
}

bool PimEditorActivity::moveCursor(const size_t to) {
  if (to == cursor) return false;
  RenderLock lock;
  cursor = std::min(to, text.size());
  scrollToCursor();
  return true;
}

bool PimEditorActivity::moveLine(const int delta) {
  const pim_text::RendererMeasure measure(renderer);
  RenderLock lock;
  const size_t line = pim::ui::lineOfCursor(lines, cursor);
  const long target = static_cast<long>(line) + delta;
  if (target < 0 || target >= static_cast<long>(lines.size())) return false;
  const int x = pim::ui::cursorX(text.data(), lines[line], cursor, measure, TextFont::Body);
  cursor = pim::ui::cursorAtX(text.data(), text.size(), lines[target], x, measure, TextFont::Body);
  scrollToCursor();
  return true;
}

void PimEditorActivity::placeCursor(const int x, const int y) {
  const Area area = textArea();
  const pim_text::RendererMeasure measure(renderer);
  RenderLock lock;
  // The gap under the last whole ruled line counts as that line.
  const int row = std::min((y - area.top) / area.lineHeight, area.lines - 1);
  const size_t line = std::min<size_t>(firstLine + static_cast<size_t>(row), lines.size() - 1);
  cursor = pim::ui::cursorAtX(text.data(), text.size(), lines[line], x - area.left, measure, TextFont::Body);
  scrollToCursor();
}

bool PimEditorActivity::activate(const int16_t value, const bool longPress) {
  switch (value) {
    case fui::QWERTY_KEY_SHIFT: {
      RenderLock lock;
      shifted = !shifted;
      buildLayer();
      return true;
    }
    case fui::QWERTY_KEY_MODE: {
      RenderLock lock;
      symbols = !symbols;
      shifted = false;
      buildLayer();
      scrollToCursor();  // the keyboard's height, and so the lines shown, can change
      return true;
    }
    case fui::QWERTY_KEY_LANG: {
      const fui::KeyboardLayoutId nextId = keyboard_layouts::next(layoutId);
      if (nextId == layoutId) return false;
      RenderLock lock;
      layoutId = nextId;
      shifted = false;
      buildLayer();
      scrollToCursor();
      return true;
    }
    case fui::QWERTY_KEY_ENTER:  // OK
      setResult(KeyboardResult{text});
      finish();
      return false;
    case fui::QWERTY_KEY_BACKSPACE:
      backspace();
      return true;
    default: {
      const char* out = longPress ? fui::keyboardAltOutputFor(layer, value) : nullptr;
      if (!out) out = fui::keyboardOutputFor(layer, value);
      if (!out || !insert(out)) return false;
      if (shifted && !symbols) {  // shift lets go after one character
        RenderLock lock;
        shifted = false;
        buildLayer();
      }
      return true;
    }
  }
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
  if (tapped && tapY < keyboardRect().y && tapY >= textArea().top) {
    placeCursor(tapX, tapY);
    touchRouter.reset();
    requestUpdate();
    return;
  }

  if (interactionsReady) {
    int downX = 0;
    int downY = 0;
    const bool pressedDown = mappedInput.wasScreenTouchDown(downX, downY);
    int heldX = 0;
    int heldY = 0;
    const bool inContact = mappedInput.isScreenTouchHeld(heldX, heldY);
    const fui::TouchHoldRouter::Result result = touchRouter.update(
        interactions, pressedDown, static_cast<int16_t>(downX), static_cast<int16_t>(downY), tapped,
        static_cast<int16_t>(tapX), static_cast<int16_t>(tapY), inContact, millis());
    if (result.event) {
      if (activate(result.event.value, result.event.longPress)) {
        haptic_feedback::touchAction(result.event.longPress);
        requestUpdate();
      }
      return;
    }
    if (result.activeChanged) requestUpdate();
    if (pressedDown || tapped) return;
  }

  // The buttons move the cursor, which also scrolls a long note.
  bool moved = false;
  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    moved = moveCursor(pim::ui::previousChar(text.data(), cursor));
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    moved = moveCursor(pim::ui::nextChar(text.data(), text.size(), cursor));
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    moved = moveLine(-1);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    moved = moveLine(1);
  }
  if (moved) requestUpdate();
}

void PimEditorActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, title.c_str());

  // The text, a line at a time, on dotted rules as in the note view.
  const Area area = textArea();
  const pim_text::RendererMeasure measure(renderer);
  const int fontId = pim_text::fontFor(TextFont::Body);
  const size_t cursorLine = pim::ui::lineOfCursor(lines, cursor);
  char shown[256];
  for (int row = 0; row < area.lines; ++row) {
    const int y = area.top + row * area.lineHeight;
    pim_text::drawRule(renderer, area.left, area.width, y + area.lineHeight - 2);
    const size_t index = firstLine + static_cast<size_t>(row);
    if (index >= lines.size()) continue;
    const WrappedLine& line = lines[index];
    const size_t n = pim_text::wholeChars(text.data() + line.start, line.end - line.start, sizeof(shown) - 1);
    std::copy(text.data() + line.start, text.data() + line.start + n, shown);
    shown[n] = '\0';
    renderer.drawText(fontId, area.left, y, shown);
    if (index == cursorLine) {
      // Spaces may hang past the edge; the cursor stays at it.
      const int x = area.left + std::min(area.width - 2, pim::ui::cursorX(text.data(), line, cursor, measure,
                                                                          TextFont::Body));
      renderer.fillRect(x, y + 2, 2, area.lineHeight - 4, true);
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
  props.selectedIndex = -1;
  props.labelText.font = layoutId == fui::KeyboardLayoutId::ArabicAr && !symbols ? fui::GfxRendererTarget::FONT_SMALL
                                                                                 : fui::GfxRendererTarget::FONT_BODY;
  props.altText.font = fui::GfxRendererTarget::FONT_SMALL;
  props.gap = props.rowGap = static_cast<int16_t>(keyGap(metrics));
  frame.target().fill(kbRect, props.background);
  props.bottomHitOverflow = static_cast<int16_t>(std::max(0, renderer.getScreenHeight() - keysRect.bottom()));
  fui::keyboard(frame, keysRect, props);
  interactions.publish();
  interactionsReady = true;

  renderer.displayBuffer();
}

#endif  // CROSSPDA_PIM
