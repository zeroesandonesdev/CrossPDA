#if CROSSPDA_PIM

#include "LearnedWordsScreen.h"

#include <I18n.h>
#include <Logging.h>

#include <cstdio>

#include "PimService.h"

namespace fui = freeink::ui;

LearnedWordsScreen::LearnedWordsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimListScreen("PimLearnedWords", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* LearnedWordsScreen::title() const { return tr(STR_PIM_LEARNED_WORDS); }

const char* LearnedWordsScreen::emptyText() const { return tr(STR_PIM_NO_LEARNED_WORDS); }

void LearnedWordsScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  loadWords();
}

void LearnedWordsScreen::loadWords() {
  pim::PVector<Row> loaded;
  const pim::PVector<pim::ui::LearnedWord>& words = PIM_SERVICE.learnedWords().words();
  loaded.reserve(words.size());
  for (const pim::ui::LearnedWord& w : words) {
    Row row;
    row.word = w.word;
    snprintf(row.count, sizeof(row.count), "%u", static_cast<unsigned>(w.count));
    loaded.push_back(std::move(row));
  }
  {
    RenderLock lock;
    rows.swap(loaded);  // the old rows are freed after the lock
    rowsChanged(true);
  }
  requestUpdate();
}

void LearnedWordsScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  item.label = rows[index].word.c_str();
  item.value = rows[index].count;
}

void LearnedWordsScreen::onRow(const uint32_t index) {
  if (index >= rows.size()) return;
  const pim::PString word = rows[index].word;
  char text[160];
  snprintf(text, sizeof(text), tr(STR_PIM_FORGET_WORD_FORMAT), word.c_str());
  confirmAction(tr(STR_PIM_FORGET_WORD), text, tr(STR_PIM_FORGET), [this, word] {
    if (!PIM_SERVICE.forgetWord(word.data(), word.size())) LOG_ERR("PIM", "Word not forgotten");
    loadWords();
  });
}

#endif  // CROSSPDA_PIM
