#pragma once

#if CROSSPDA_PIM

#include <FreeInkUIGfxRenderer.h>
#include <GfxRenderer.h>
#include <PimDateEntry.h>
#include <PimTextEdit.h>
#include <PimWords.h>

#include <atomic>
#include <climits>
#include <cstdint>
#include <string>

#include "StyledTextArea.h"
#include "activities/Activity.h"

// The organiser's note editor (design D11), on the keyboard copied from
// KeyboardEntryActivity. Two modes:
// - Title: one line of plain text; OK saves. A long press puts the caret
//   there and offers Copy (the whole field) and Paste in the bar (D38).
// - Body: a Markdown body shown formatted with its markers hidden
//   (StyledTextArea), an Enter key, a formatting row (Bold, Italic,
//   Underline, Bulleted list, Checkbox, Heading). A long press selects a
//   word, whose ends can then be dragged. Typing pushes only the band of the
//   screen that changed. With a selection, or after a long press when the
//   clipboard has text, Copy, Cut and Paste take the suggestion bar's place
//   (design D38).
// With typing aids (design D12), a bar above the keys offers three words for
// the word being typed, shift turns on where a sentence starts, and two
// spaces after a word make a full stop; the last two follow the Typing
// settings. Fields such as postcodes turn the aids off.
// Title mode fields (design D40): an email field with typing aids shows "@"
// and endings (pim::ui::suggestEmail) in the bar, with no capitals; a phone field gets a
// number pad (digits, "+", space); a date field gets a number pad whose
// digits fill the date order's pattern, returned as typed ("24/03/1980");
// with offerNoYear(), its "No year" key drops the year ("24/03", "03-24").
// Tapping the text moves the caret; Left/Right and Up/Down move it too. OK
// returns the text as a KeyboardResult; Back cancels.
class PimEditorActivity final : public Activity {
 public:
  enum class Mode : uint8_t { Title, Body };
  enum class Field : uint8_t { Text, Email, Phone, Date };  // Title mode only
  PimEditorActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string header, std::string text,
                    Mode mode, size_t maxLength = 0,  // maxLength: Title mode only
                    bool typingAids = true, Field field = Field::Text);

  // Date field: a "No year" key on the pad (contact dates, owner 2026-12-15).
  // Call before starting the activity.
  void offerNoYear() { noYearKey = true; }

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }

 private:
  struct Area {
    int left = 0;
    int top = 0;
    int width = 0;
    int bottom = 0;
    int lineHeight = 1;
    int lines = 1;  // whole lines that fit
  };
  enum class Format : uint8_t { Bold, Italic, Underline, Bullets, Checkbox, Heading, Count };

  // Loop task: each takes the render lock while it changes what render() reads.
  // Each returns false when nothing changed.
  bool insert(const char* out);
  bool backspace();
  bool enter();
  bool moveCursor(bool right);
  bool moveLine(int delta);
  void placeCursor(int x, int y);
  void buildLayer();
  bool activate(int16_t value, bool longPress);
  bool format(Format button);
  // Date field: one digit typed or pasted, if it fits the pattern.
  bool typeDateDigit(char digit);
  // The "No year" key: drops the year (keeping a typed day and month, and
  // finishing if both are in) or brings it back.
  bool toggleNoYear();
  // Under the render lock: `text` from the date digits.
  void fillDateText();
  bool numberPad() const { return field == Field::Phone || field == Field::Date; }
  // Copy, Cut or Paste, by its slot in the bar (Title mode: no Cut).
  enum ClipSlot : uint8_t { kCopySlot, kCutSlot, kPasteSlot };
  static constexpr int kClipSlots = kPasteSlot + 1;
  bool clipAction(ClipSlot slot);
  bool clipBarShown() const;
  // Loop task, after the text, caret or layer changed: sets the automatic
  // shift, and marks the suggestions for refreshSuggestions().
  void updateTypingAids();
  // Loop task, once typing pauses: looks the word up (reads the card).
  // True if the bar changed.
  bool refreshSuggestions();
  bool caretInWord() const;
  void beforeCaret(pim::PString& out) const;
  bool acceptSuggestion(size_t index);
  // Two spaces after a word: the first becomes a full stop. True if it did.
  bool fullStop();
  // Long presses in the text, and in Body mode handle drags. True if it used the touch.
  bool touchText(bool pressedDown, int downX, int downY, bool inContact, int heldX, int heldY);

  // Under the render lock.
  void buildNumberPad();
  void rewrap();  // Title mode
  void scrollToCursor();
  void refreshArea();  // Body mode: lays out, and marks the band that changed
  void markChanged(int y);
  Area textArea() const;
  int formatRowTop() const;
  int suggestTop() const;
  freeink::ui::Rect keyboardRect() const;
  const freeink::ui::KeyboardLayout& builtinLayer() const;
  void drawFormatRow() const;
  void drawSuggestions() const;
  void drawClipBar() const;
  bool formatOn(Format button) const;

  std::string header;
  Mode mode;
  size_t maxLength;
  bool typingAids;
  Field field;
  // Email field: where an accepted suggestion starts replacing the text.
  size_t suggestFrom = 0;
  // Date field, under the render lock: the digits typed; `text` is them in the pattern.
  pim::ui::DateOrder dateOrder = pim::ui::DateOrder::DayMonthYear;
  char dateDigits[pim::ui::kDateDigits] = {};
  size_t dateCount = 0;
  bool noYearKey = false;  // set before onEnter()
  bool noYear = false;     // the pattern has no year
  // Read by render() under the render lock.
  pim::PString suggestions[pim::ui::kSuggestions];
  size_t suggestionCount = 0;
  // Loop task: the bar no longer matches the text; looked up after a pause.
  bool suggestionsStale = false;
  unsigned long typedAt = 0;
  // Title mode, read by render() under the render lock.
  std::string text;
  size_t cursor = 0;
  pim::PVector<pim::ui::WrappedLine> lines;
  uint32_t firstLine = 0;  // first line shown
  // Body mode.
  StyledTextArea area;
  // Read by render() under the render lock: the clipboard has text, and a
  // long press asked for the Copy/Paste bar (until the next change).
  bool canPaste = false;
  bool clipMenu = false;
  // The top of the screen band to push next; INT_MAX pushes it all.
  int changedTop = INT_MAX;
  bool firstDraw = true;
  // Touches in the text: a long press selects a word in Body mode (a selection
  // end can be dragged) or shows the Copy/Paste bar in Title mode.
  bool touchDown = false;
  int touchX = 0;
  int touchY = 0;
  unsigned long touchAt = 0;
  bool longPressed = false;
  bool dragging = false;
  bool dragStart = false;  // which end is dragged

  freeink::ui::KeyboardLayoutId layoutId = freeink::ui::KeyboardLayoutId::QwertyEn;
  bool showLangKey = false;
  bool shifted = false;
  bool autoShift = false;  // shifted by a sentence start, not by the Shift key
  bool symbols = false;
  // The current layer, with Enter added before OK in Body mode.
  static constexpr int kMaxBottomKeys = 6;
  freeink::ui::KeyboardRow layerRows[freeink::ui::KeyboardLayoutBuffer::MAX_ROWS];
  freeink::ui::KeyboardKey bottomKeys[kMaxBottomKeys];
  freeink::ui::KeyboardKey dateRow2[4];  // the Date pad's second row with "No year"
  freeink::ui::KeyboardLayout layer;

  // Key hit areas, published by render() and routed by loop(), as in KeyboardEntryActivity.
  freeink::ui::InteractionBuffer<56> interactions;
  freeink::ui::TouchHoldRouter touchRouter;
  std::atomic<bool> interactionsReady{false};
};

#endif  // CROSSPDA_PIM
