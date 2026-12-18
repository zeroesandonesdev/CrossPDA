#if CROSSPDA_PIM

#include "PimReaderNotes.h"

#include <Logging.h>
#include <Memory.h>
#include <PimHighlights.h>

#include "PimService.h"
#include "ShareScreen.h"

namespace pim_reader {

bool sendHighlight(const std::string& path, const std::string& book, const std::string& author,
                   const std::string& chapter, const std::string& text) {
  if (!PIM_SERVICE.isOpen()) return false;
  pim::ui::HighlightSource source;
  source.path = path.c_str();
  source.book = book.c_str();
  source.author = author.c_str();
  source.chapter = chapter.c_str();
  const pim::ui::ItemSettings& items = PIM_SERVICE.settings().items;
  const bool sent = pim::ui::sendHighlight(PIM_SERVICE.store(), text.data(), text.size(), source,
                                           items.highlightPerBook, items.highlightNotebook);
  if (!sent) LOG_ERR("PIM", "Highlight not sent: %u", static_cast<unsigned>(PIM_SERVICE.store().lastError()));
  return sent;
}

void copyHighlight(const std::string& text) { PIM_SERVICE.setClipboard(text.data(), text.size()); }

bool highlightsToNotebook() { return PIM_SERVICE.isOpen() && PIM_SERVICE.settings().items.highlightsToNotebook; }

std::unique_ptr<Activity> makeShare(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& text,
                                    const std::string& path, const std::string& book, const std::string& author,
                                    const std::string& chapter) {
  if (!PIM_SERVICE.isOpen() || text.empty()) return nullptr;
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  const pim::ui::AppSlot slot = history.empty() ? pim::ui::AppSlot::Today : history.top().app;
  // The text and the book's details in PSRAM for as long as Share is open
  // (the text is at most the reader's 4 KB selection).
  auto share =
      makeUniqueNoThrow<ShareScreen>(renderer, mappedInput, slot, pim::PString(text.c_str()), pim::RecordId{}, false);
  if (!share) {
    LOG_ERR("PIM", "OOM: Share from a book");
    return nullptr;
  }
  share->fromBook(pim::PString(path.c_str()), pim::PString(book.c_str()), pim::PString(author.c_str()),
                  pim::PString(chapter.c_str()));
  return share;
}

}  // namespace pim_reader

#endif  // CROSSPDA_PIM
