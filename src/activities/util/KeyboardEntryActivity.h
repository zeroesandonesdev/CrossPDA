#pragma once
#include <FreeInkUIGfxRenderer.h>
#include <GfxRenderer.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <utility>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

enum class InputType { Text, Password, Url };

// Text entry on the FreeInkUI keyboard component: the SDK layout tables and
// keyboard() do the key rendering and hit-rect registration, InteractionBuffer
// routes taps/long-presses, and this activity owns the text field, cursor
// editing, and the URL snippet layouts.
class KeyboardEntryActivity : public Activity {
 public:
  explicit KeyboardEntryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                 std::string title = "Enter Text", std::string initialText = "",
                                 const size_t maxLength = 0, InputType inputType = InputType::Text,
                                 const bool newLines = false)
      : Activity("KeyboardEntry", renderer, mappedInput),
        title(std::move(title)),
        text(std::move(initialText)),
        maxLength(maxLength),
        inputType(inputType)
#if CROSSPDA_PIM
        ,
        newLines(newLines && inputType == InputType::Text)
#endif
  {
    (void)newLines;
  }

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }

 private:
  std::string title;
  std::string text;
  size_t maxLength;
  InputType inputType;
  // Text with line breaks: the bottom row gains an Enter key and the field
  // scrolls to keep the cursor line in view. Only the organiser asks for it,
  // so other builds compile it out.
#if CROSSPDA_PIM
  bool newLines;
#else
  static constexpr bool newLines = false;
#endif
  bool passwordVisible = false;

  ButtonNavigator buttonNavigator;

  // Keyboard layers. The letter/symbol layers come from the SDK's builtin
  // layouts (with the always-visible number row); the URL layers are
  // app-defined tables in the .cpp.
  freeink::ui::KeyboardLayoutId layoutId = freeink::ui::KeyboardLayoutId::QwertyEn;
  // Asks the SDK for a layout variant with the language key. Only the Latin
  // layouts honour it; the Cyrillic, Hebrew and Arabic tables carry the key
  // either way.
  // Resolved once in onEnter(): the set cannot change while a keyboard is on
  // screen, and currentLayout() runs on every loop pass.
  bool showLangKey = false;
  bool shifted = false;
  bool symbols = false;
  bool urlPanel = false;  // URL snippet panel replaces the letter layer

#if CROSSPDA_PIM
  // The widest built-in bottom row has five keys; Enter makes six.
  static constexpr int kEnterRowKeys = 6;
  // The current layer with Enter added to its bottom row (newLines only).
  // Rebuilt by the loop task under the render lock when the layer changes.
  freeink::ui::KeyboardRow enterRows[freeink::ui::KeyboardLayoutBuffer::MAX_ROWS];
  freeink::ui::KeyboardKey enterBottomRow[kEnterRowKeys];
  freeink::ui::KeyboardLayout enterLayout;
#endif

  // First field line drawn by the last render: the field scrolls when the
  // text has more lines than fit above the keys. Read by taps on the loop
  // task, which map against the last drawn window until the next render.
  std::atomic<int> drawnFirstLine{0};

  // Key hit rects registered by the keyboard component during render(); loop()
  // routes touch snapshots against them. The 5-row EN layout registers 41 keys,
  // Cyrillic's wider rows (12/11/11 against 10/9/9) exactly 48, so 56 restores
  // the headroom. Two generations of 16-byte entries: 256 bytes for the eight
  // extra slots, no heap.
  freeink::ui::InteractionBuffer<56> interactions;

  // GPIO selection over the current layout grid (row/col in layout terms;
  // the bottom action row is just the last row).
  int selRow = 0;
  int selCol = 0;

  bool confirmHeld = false;
  bool confirmLongHandled = false;

  bool cursorMode = false;
  bool togglePos = false;
  size_t cursorPos = 0;  // byte offset into text (always on a code point boundary)
  bool upHeld = false;
  bool upLongHandled = false;
  bool downHeld = false;
  bool downLongHandled = false;
  bool rightHeld = false;
  bool rightLongHandled = false;
  size_t savedCursorPos = 0;
  size_t rightStartCursorPos = 0;

  // Tap/hold routing (threshold long-press, release swallow, slide re-arm)
  // lives in the SDK; loop() feeds it the level-triggered touch state.
  freeink::ui::TouchHoldRouter touchRouter;

  // loop() runs on the main task while render() rebuilds the interaction
  // table on the render task; render() opts `interactions` into the SDK's
  // double-buffered publish cycle (beginPublishCycle()/publish()) so
  // TouchHoldRouter's routePublished()-based reads in loop() always see a
  // complete, previously-published table, never one mid-rebuild — no taps
  // dropped for that reason anymore. interactionsReady itself gates only
  // before the very first publish (nothing registered yet). Do not clear it
  // for later renders: the point of retaining the published generation is
  // that loop() can keep routing a release while the next frame is built.
  // atomic (not volatile) so the flag also orders the first table publication
  // on dual-core targets.
  std::atomic<bool> interactionsReady{false};

  int delPressCount = 0;
  bool hintVisible = false;
  unsigned long hintShowTime = 0;

  void onComplete(std::string text);
  void onCancel();
  bool cursorPositionFromPoint(int x, int y, size_t& position) const;
  std::string displayTextForCurrentState() const;
  // Advance of s[start, end) measured in place by temporarily null-terminating
  // at `end` — avoids a substr temporary per measurement.
  int measureRange(std::string& s, int start, int end) const;
  bool rangeIsRtl(std::string& s, int start, int end) const;
  // Largest line end in (start, s.length()] whose advance fits maxWidth.
  // Binary search over the monotonic prefix advance; always advances at least
  // one byte so an oversized glyph cannot stall the wrap loop.
  int lineBreakEnd(std::string& s, int start, int maxWidth) const;

  const freeink::ui::KeyboardLayout& currentLayout() const;
  const freeink::ui::KeyboardLayout& builtinLayout() const;
  // Call after shift, symbols or script change: rebuilds the Enter layer and
  // keeps the selection on the grid.
  void layerChanged();
  void buildEnterLayout();
  // End of a field line's text: a line ending in a line break stops before it.
  int lineTextEnd(const std::string& s, int start, int end) const;
  // True when the line [start, end) is followed by another (possibly empty) line.
  bool lineContinues(const std::string& s, int start, int end) const;
  // Field lines that fit above the keys (no limit without newLines).
  int fieldLineCount(int inputStartY, int lineHeight) const;
  // Index of the field line holding byte `pos`, and the number of lines.
  int lineOfPosition(std::string& s, size_t pos, int maxWidth, int& lineCount) const;
  const freeink::ui::KeyboardKey* selectedKey() const;
  int selectedLogicalIndex() const;
  void clampSelection();
  void moveSelectionRow(int delta);
  void moveSelectionCol(int delta);
  bool syncSelectionToValue(int16_t value);
  // Handles one key activation (by stable key id). Returns true when the
  // screen needs a repaint; OK/cancel finish the activity instead.
  bool activateValue(int16_t value, bool longPress);
  bool clearAllOrAltOnSelected();

  void insertUtf8(const char* out);
  bool backspaceUtf8();
  static size_t utf8Prev(const std::string& s, size_t pos);
  static size_t utf8Next(const std::string& s, size_t pos);

  freeink::ui::Rect keyboardRect() const;

  static constexpr uint16_t LONG_PRESS_MS = 500;
  static constexpr uint16_t DEL_LONG_PRESS_MS = 1500;
  static constexpr uint16_t TOUCH_LONG_PRESS_MS = 350;
  static constexpr uint16_t TOUCH_DEL_LONG_PRESS_MS = 900;

  // App-specific key id: toggles the URL snippet panel (URL fields only).
  static constexpr int16_t URL_PANEL_KEY = -3;
  // Enter key in the newLines layer; inserts "\n" through its output.
  static constexpr int16_t NEW_LINE_KEY = '\n';
};
