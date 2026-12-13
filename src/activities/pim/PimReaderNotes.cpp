#if CROSSPDA_PIM

#include "PimReaderNotes.h"

#include <Logging.h>
#include <PimHighlights.h>

#include "PimService.h"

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

}  // namespace pim_reader

#endif  // CROSSPDA_PIM
