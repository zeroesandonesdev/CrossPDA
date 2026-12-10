#pragma once

#if CROSSPDA_PIM

#include <FreeInkUIGfxRenderer.h>
#include <GfxRenderer.h>
#include <PimTextEdit.h>

#include <atomic>
#include <climits>
#include <cstdint>
#include <string>

#include "StyledTextArea.h"
#include "activities/Activity.h"

// The organiser's note editor (design D11), on the keyboard copied from
// KeyboardEntryActivity. Two modes:
// - Title: one line of plain text; OK saves.
// - Body: a Markdown body shown formatted with its markers hidden
//   (StyledTextArea), an Enter key, a formatting row (Bold, Italic,
//   Underline, Bulleted list, Checkbox, Heading) and the space the word
//   suggestions will take (7.4). A long press selects a word, whose ends can
//   then be dragged. Typing pushes only the band of the screen that changed.
// Tapping the text moves the caret; Left/Right and Up/Down move it too. OK
// returns the text as a KeyboardResult; Back cancels.
class PimEditorActivity final : public Activity {
 public:
  enum class Mode : uint8_t { Title, Body };
  PimEditorActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string header, std::string text,
                    Mode mode, size_t maxLength = 0);  // maxLength: Title mode only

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
  // Body mode: long presses and handle drags in the text. True if it used the touch.
  bool touchText(bool pressedDown, int downX, int downY, bool inContact, int heldX, int heldY);

  // Under the render lock.
  void rewrap();  // Title mode
  void scrollToCursor();
  void refreshArea();  // Body mode: lays out, and marks the band that changed
  void markChanged(int y);
  Area textArea() const;
  int formatRowTop() const;
  freeink::ui::Rect keyboardRect() const;
  const freeink::ui::KeyboardLayout& builtinLayer() const;
  void drawFormatRow() const;
  bool formatOn(Format button) const;

  std::string header;
  Mode mode;
  size_t maxLength;
  // Title mode, read by render() under the render lock.
  std::string text;
  size_t cursor = 0;
  pim::PVector<pim::ui::WrappedLine> lines;
  uint32_t firstLine = 0;  // first line shown
  // Body mode.
  StyledTextArea area;
  // The top of the screen band to push next; INT_MAX pushes it all.
  int changedTop = INT_MAX;
  bool firstDraw = true;
  // Touches in the text: a long press selects a word; a selection end can be dragged.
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
  bool symbols = false;
  // The current layer, with Enter added before OK in Body mode.
  static constexpr int kMaxBottomKeys = 6;
  freeink::ui::KeyboardRow layerRows[freeink::ui::KeyboardLayoutBuffer::MAX_ROWS];
  freeink::ui::KeyboardKey bottomKeys[kMaxBottomKeys];
  freeink::ui::KeyboardLayout layer;

  // Key hit areas, published by render() and routed by loop(), as in KeyboardEntryActivity.
  freeink::ui::InteractionBuffer<56> interactions;
  freeink::ui::TouchHoldRouter touchRouter;
  std::atomic<bool> interactionsReady{false};
};

#endif  // CROSSPDA_PIM
