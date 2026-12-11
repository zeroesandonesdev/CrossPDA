#pragma once

#if CROSSPDA_PIM

#include "PimListScreen.h"

// Settings > Typing > Learned words (spec pim-text-entry "The user's words
// are learned"): the words learned from saves, A to Z, each with how often it
// was used. Tapping a word asks, then forgets it, so it is no longer
// suggested from the user's words.
class LearnedWordsScreen final : public PimListScreen {
 public:
  LearnedWordsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void onEnterScreen() override;

  uint32_t listCount() const override { return static_cast<uint32_t>(rows.size()); }
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  pim::RecordId rowId(uint32_t /*index*/) const override { return pim::RecordId{}; }
  bool alignedPages() const override { return true; }
  const char* emptyText() const override;

 private:
  struct Row {
    pim::PString word;
    char count[12] = "";
  };
  // Loop task: copies the words, then swaps them in under RenderLock.
  void loadWords();

  // Read by the render task under RenderLock.
  pim::PVector<Row> rows;
};

#endif  // CROSSPDA_PIM
