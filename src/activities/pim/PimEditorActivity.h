#pragma once

#if CROSSPDA_PIM

#include <FreeInkUIGfxRenderer.h>
#include <GfxRenderer.h>
#include <PimTextEdit.h>

#include <atomic>
#include <cstdint>
#include <string>

#include "activities/Activity.h"

// The organiser's plain-text note editor (design D11, task 3.5): the text on
// ruled lines at the top, edited in place with a cursor, and the keyboard
// under it with an Enter key. Tapping the text moves the cursor; Left/Right
// and Up/Down move it too. OK returns the text as a KeyboardResult; Back
// cancels. Task 7.2 adds formatting and suggestions to this screen.
class PimEditorActivity final : public Activity {
 public:
  PimEditorActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string title, std::string text,
                    size_t maxLength);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }

 private:
  struct Area {
    int left = 0;
    int top = 0;
    int width = 0;
    int lineHeight = 1;
    int lines = 1;  // whole lines that fit above the keys
  };

  // Loop task: each takes the render lock while it changes what render() reads.
  // Each returns false when nothing changed.
  bool insert(const char* out);
  void backspace();
  bool moveCursor(size_t to);
  bool moveLine(int delta);
  void placeCursor(int x, int y);
  void buildLayer();
  bool activate(int16_t value, bool longPress);

  // Under the render lock: re-wrap after a text change; keep the cursor line shown.
  void rewrap();
  void scrollToCursor();
  Area textArea() const;
  freeink::ui::Rect keyboardRect() const;
  const freeink::ui::KeyboardLayout& builtinLayer() const;

  std::string title;
  size_t maxLength;
  // Read by render() under the render lock.
  std::string text;
  size_t cursor = 0;
  pim::PVector<pim::ui::WrappedLine> lines;
  uint32_t firstLine = 0;  // first line shown

  freeink::ui::KeyboardLayoutId layoutId = freeink::ui::KeyboardLayoutId::QwertyEn;
  bool showLangKey = false;
  bool shifted = false;
  bool symbols = false;
  // The current layer with Enter added before OK.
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
