#if CROSSPDA_PIM

#include "HighlightsScreen.h"

#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Logging.h>
#include <Memory.h>
#include <PimFrameLayout.h>
#include <PimShare.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "ClippingStore.h"
#include "LibraryScreen.h"
#include "PimDeviceTime.h"
#include "PimNavigation.h"
#include "PimService.h"
#include "PimTextRender.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"
#include "clippings/ClippingPreview.h"

namespace fui = freeink::ui;

namespace {

enum ListAction : uint8_t { kPrevious, kNext };
constexpr char kClippingsDir[] = "/.crosspoint/clippings";  // ClippingStore's folder
constexpr size_t kNameSize = 256;
constexpr size_t kStartMax = 120;  // a row shows less; the list truncates it
constexpr int16_t kSide = 16;
constexpr int16_t kTop = 8;
constexpr size_t kMaxLineBytes = 255;  // more than a screen line holds

// The keys of the clipping stores in CrossPoint's folder, sorted.
pim::PVector<uint64_t> storeKeys() {
  pim::PVector<uint64_t> keys;
  HalFile dir = Storage.open(kClippingsDir);
  if (!dir || !dir.isDirectory()) return keys;
  char name[kNameSize];
  for (HalFile file = dir.openNextFile(); file; file = dir.openNextFile()) {
    if (file.isDirectory()) continue;
    file.getName(name, sizeof(name));
    uint64_t key = 0;
    if (pim::ui::highlightStoreKey(name, key)) keys.push_back(key);
  }
  std::sort(keys.begin(), keys.end());
  return keys;
}

uint64_t pathKey(const std::string& path) { return std::hash<std::string>{}(path); }

// Calls `found(path, title)` for each book in the recent books and the
// library index with a clipping store in `keys` (once per path), until it
// returns false.
template <typename Found>
void forEachBookWithStore(GfxRenderer& renderer, const pim::PVector<uint64_t>& keys, Found found) {
  if (keys.empty()) return;
  pim::PVector<pim::PString> seen;
  const auto offer = [&](const std::string& path, const std::string& title) {
    if (!std::binary_search(keys.begin(), keys.end(), pathKey(path))) return true;
    if (!Storage.exists(path.c_str())) return true;  // the book was removed (spec "Book removed")
    const pim::PString key(path.c_str());
    if (std::find(seen.begin(), seen.end(), key) != seen.end()) return true;
    seen.push_back(key);
    return found(path, title);
  };
  for (const RecentBook& recent : RECENT_BOOKS.getBooks()) {
    if (!offer(recent.path, recent.title)) return;
  }
  // A few hundred bytes for the open index, freed when this returns.
  auto index = makeUniqueNoThrow<library::LibraryIndexFile>();
  // Rebuilt first when dirty, so a moved book is found at its new path.
  if (!index || !LibraryScreen::openFreshIndex(renderer, *index, false)) return;
  std::string path;
  std::string title;
  for (uint16_t ordinal = 0; ordinal < index->bookCount(); ++ordinal) {
    library::ClixRecord record;
    path.clear();
    title.clear();
    if (!index->readRecord(ordinal, record) || !index->readPath(record, path)) continue;
    if (!std::binary_search(keys.begin(), keys.end(), pathKey(path))) continue;  // titles only for books with some
    if (!index->readTitle(record, title) || title.empty()) index->readName(record, title);
    if (!offer(path, title)) return;
  }
}

// Unloads the clipping store when it goes out of scope.
struct StoreLoaded {
  bool ok;
  explicit StoreLoaded(const std::string& path) : ok(CLIPPINGS.loadForBook(path, "", "", "epub")) {}
  ~StoreLoaded() { CLIPPINGS.unload(); }
};

}  // namespace

int64_t HighlightsScreen::bookKey(const std::string& path) { return static_cast<int64_t>(pathKey(path)); }

HighlightsScreen::HighlightsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const int64_t book)
    : PimListScreen("PimHighlights", renderer, mappedInput, pim::ui::AppSlot::Today), book(book) {}

const char* HighlightsScreen::title() const {
  return book != 0 && !bookTitle.empty() ? bookTitle.c_str() : tr(STR_PIM_HIGHLIGHTS);
}

const char* HighlightsScreen::emptyText() const { return tr(STR_PIM_NO_HIGHLIGHTS); }

const char* HighlightsScreen::actionLabel(const uint8_t index) const {
  return index == kPrevious ? tr(STR_PIM_PREVIOUS) : tr(STR_PIM_NEXT);
}

bool HighlightsScreen::actionEnabled(const uint8_t index) const {
  if (index == kPrevious) return listTop > 0;
  return listTop + rowsPerPage() < listCount();
}

void HighlightsScreen::onAction(const uint8_t index) {
  onButtonAction(index == kPrevious ? pim::ui::ButtonAction::Previous : pim::ui::ButtonAction::Next);
}

void HighlightsScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  load();
}

uint32_t HighlightsScreen::listCount() const {
  return static_cast<uint32_t>(book == 0 ? bookOrder.size() : highlights.size());
}

void HighlightsScreen::loadBooks() {
  pim::PVector<Book> loadedBooks;
  pim::PVector<pim::ui::BookmarkBook> loadedGroups;
  forEachBookWithStore(renderer, storeKeys(), [&](const std::string& path, const std::string& title) {
    const StoreLoaded store(path);
    if (!store.ok || CLIPPINGS.clippingCount() == 0) return true;
    Book entry;
    entry.path = path.c_str();
    entry.key = bookKey(path);
    pim::ui::BookmarkBook group;
    group.title = title.empty() ? pim::PString(tr(STR_LIBRARY_UNKNOWN_TITLE)) : pim::PString(title.c_str());
    group.count = static_cast<uint16_t>(std::min<size_t>(CLIPPINGS.clippingCount(), UINT16_MAX));
    for (size_t i = 0; i < CLIPPINGS.clippingCount(); ++i) {
      group.newest = std::max<int64_t>(group.newest, CLIPPINGS.clippingAt(i)->timestamp);
    }
    snprintf(entry.count, sizeof(entry.count), "%u", static_cast<unsigned>(group.count));
    loadedBooks.push_back(std::move(entry));
    loadedGroups.push_back(std::move(group));
    return true;
  });
  pim::PVector<uint16_t> loadedOrder = pim::ui::booksNewestFirst(loadedGroups);
  {
    RenderLock lock;  // the old lists are freed after the lock
    books.swap(loadedBooks);
    groups.swap(loadedGroups);
    bookOrder.swap(loadedOrder);
    rowsChanged(true);
  }
  requestUpdate();
}

void HighlightsScreen::loadHighlights() {
  std::string path(bookPath.c_str());  // found once: a return from a highlight keeps it
  std::string title(bookTitle.c_str());
  if (path.empty()) {
    forEachBookWithStore(renderer, storeKeys(), [&](const std::string& found, const std::string& foundTitle) {
      if (bookKey(found) != book) return true;
      path = found;
      title = foundTitle;
      return false;
    });
  }
  pim::PVector<Highlight> loaded;
  if (!path.empty()) {
    const StoreLoaded store(path);
    const size_t count = store.ok ? std::min<size_t>(CLIPPINGS.clippingCount(), UINT16_MAX) : 0;
    pim::PVector<pim::ui::HighlightPlace> places;
    places.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      const Clipping& clipping = *CLIPPINGS.clippingAt(i);
      pim::ui::HighlightPlace place;
      place.spine = clipping.spineIndex;
      place.page = clipping.startPage;
      place.offset = clipping.startOffset;
      places.push_back(place);
    }
    const pim_time::DeviceLocalTime time;
    const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
    char preview[clippingPreview::BUFFER_BYTES];  // the store's preview size
    // The previews from one open store file, as ClippingStore::readClippingPreview reads each.
    char storePath[64];
    snprintf(storePath, sizeof(storePath), "%s/epub_%llu.bin", kClippingsDir,
             static_cast<unsigned long long>(pathKey(path)));
    HalFile file;
    const bool readable = Storage.openFileForRead("PIM", storePath, file);
    loaded.reserve(count);
    for (const uint16_t i : pim::ui::highlightOrder(places)) {
      const Clipping& clipping = *CLIPPINGS.clippingAt(i);
      Highlight highlight;
      highlight.index = i;
      highlight.spine = clipping.spineIndex;
      highlight.page = clipping.startPage;
      highlight.offset = clipping.startOffset;
      highlight.textOffset = clipping.textOffset;
      size_t length = 0;
      if (readable && clipping.textLength > 0 && file.seek(clipping.textOffset) &&
          clippingPreview::read(file, clipping.textLength, preview, sizeof(preview), length)) {
        pim::ui::shareOneLine(preview, length, kStartMax, highlight.start);
      }
      if (clipping.timestamp > 0) {
        uint32_t day = 0;
        uint16_t minute = 0;
        time.split(static_cast<int64_t>(clipping.timestamp) * 1000, day, minute);
        pim::ui::formatDate(highlight.date, sizeof(highlight.date), day, pim::ui::DateStyle::DayMonth, order,
                            pim::ui::kEnglishDateNames);
      }
      loaded.push_back(std::move(highlight));
    }
  }
  pim::PString loadedPath(path.c_str());
  pim::PString loadedTitle(title.c_str());
  {
    RenderLock lock;
    highlights.swap(loaded);
    bookPath.swap(loadedPath);
    bookTitle.swap(loadedTitle);
    rowsChanged(true);
  }
  requestUpdate();
}

void HighlightsScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  if (book == 0) {
    if (index >= bookOrder.size() || bookOrder[index] >= books.size()) return;
    item.label = groups[bookOrder[index]].title.c_str();
    item.value = books[bookOrder[index]].count;
    return;
  }
  if (index >= highlights.size()) return;
  const Highlight& highlight = highlights[index];
  item.label = highlight.start.empty() ? "..." : highlight.start.c_str();
  item.value = highlight.date;
}

pim::RecordId HighlightsScreen::rowId(const uint32_t index) const {
  // Not a record: the row's place, so Back returns to its page.
  pim::RecordId id{};
  id[0] = static_cast<uint8_t>(index & 0xFF);
  id[1] = static_cast<uint8_t>(index >> 8);
  id[15] = 0xB2;  // never the zero id
  return id;
}

void HighlightsScreen::onRow(const uint32_t index) {
  if (book == 0) {
    if (index >= bookOrder.size() || bookOrder[index] >= books.size()) return;
    app.clearTapFlash();
    PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenBookHighlights,
                              books[bookOrder[index]].key);
    return;
  }
  if (index >= highlights.size() || bookPath.empty()) return;
  // As the reader's clipping list: the chapter and page, and the text offset
  // when anchored (no saved progress, which would move to the book's start).
  const Highlight& highlight = highlights[index];
  ProgressChangeResult start;
  start.spineIndex = highlight.spine;
  start.page = highlight.page;
  if (highlight.offset != UINT32_MAX) {
    start.hasVisibleTextOffset = true;
    start.visibleTextOffset = highlight.offset;
  }
  std::string path(bookPath.c_str());
  app.clearTapFlash();
  PimNavigation::markReturn();  // leaving the book comes back here
  activityManager.goToReaderAt(std::move(path), start);
}

void HighlightsScreen::onRowLongPress(const uint32_t index) {
  if (book == 0 || index >= highlights.size()) return;
  const Highlight& highlight = highlights[index];
  const pim::RecordId ref = pim::ui::highlightRef(static_cast<uint64_t>(book), highlight.index, highlight.textOffset);
  app.clearTapFlash();
  PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenHighlight, pim::ui::AppSlot::Today, ref);
}

HighlightViewScreen::HighlightViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         const pim::RecordId& ref)
    : PimScreen("PimHighlight", renderer, mappedInput, pim::ui::AppSlot::Today), ref(ref) {}

const char* HighlightViewScreen::title() const {
  return bookTitle.empty() ? tr(STR_PIM_HIGHLIGHTS) : bookTitle.c_str();
}

bool HighlightViewScreen::readHighlight(std::string& path, std::string& title, pim::PString& out) const {
  uint64_t key = 0;
  uint16_t index = 0;
  uint32_t textOffset = 0;
  if (!pim::ui::readHighlightRef(ref, key, index, textOffset)) return false;
  forEachBookWithStore(renderer, storeKeys(), [&](const std::string& found, const std::string& foundTitle) {
    if (pathKey(found) != key) return true;
    path = found;
    title = foundTitle;
    return false;
  });
  if (path.empty()) return false;
  const StoreLoaded store(path);
  std::string full;  // at most CLIPPING_TEXT_MAX, freed on return
  // By its place in the store, if the store still holds it there.
  if (!store.ok || index >= CLIPPINGS.clippingCount() || CLIPPINGS.clippingAt(index)->textOffset != textOffset ||
      !CLIPPINGS.readClippingText(index, full)) {
    return false;
  }
  out = full.c_str();
  return true;
}

void HighlightViewScreen::deleteHighlight() {
  uint64_t key = 0;
  uint16_t index = 0;
  uint32_t textOffset = 0;
  bool deleted = false;
  if (pim::ui::readHighlightRef(ref, key, index, textOffset) && !bookPath.empty()) {
    const StoreLoaded store(std::string(bookPath.c_str()));
    // Removed by its place, if the store still holds it there; the store
    // records the deletion for CrossPoint Sync, as the reader's list does.
    deleted = store.ok && index < CLIPPINGS.clippingCount() &&
              CLIPPINGS.clippingAt(index)->textOffset == textOffset && CLIPPINGS.removeClippingAt(index);
  }
  if (!deleted) {
    LOG_ERR("PIM", "Highlight not deleted");
    showMessage(tr(STR_PIM_HIGHLIGHTS), tr(STR_PIM_HIGHLIGHT_DELETE_FAILED));
    return;
  }
  PimNavigation::back(renderer, mappedInput);  // to the book's highlights, read again
}

void HighlightViewScreen::onEnterScreen() {
  std::string path;
  std::string titleText;
  pim::PString loadedText;
  const bool ok = readHighlight(path, titleText, loadedText);
  if (!ok) LOG_ERR("PIM", "Highlight not read");
  pim::PString loadedPath(path.c_str());
  pim::PString loadedTitle(titleText.c_str());
  {
    RenderLock lock;
    found = ok;
    bookPath.swap(loadedPath);
    bookTitle.swap(loadedTitle);
    text.swap(loadedText);
  }
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  const int font = pim_text::fontFor(pim::ui::TextFont::Body);
  pim::PVector<pim::ui::TextLine> wrapped;
  char buffer[kMaxLineBytes + 1];
  const auto widthOf = [&](const char* from, const size_t length) {
    const size_t n = std::min(length, kMaxLineBytes);
    std::copy(from, from + n, buffer);
    buffer[n] = '\0';
    return renderer.getTextWidth(font, buffer);
  };
  // CLIPPING_TEXT_MAX bytes make at most that many lines.
  pim::ui::wrapLines(text.c_str(), text.size(), frame.content.width - 2 * kSide, widthOf, CLIPPING_TEXT_MAX, wrapped);
  const int lineHeight = std::max(1, renderer.getLineHeight(font));
  const int footer = renderer.getLineHeight(SMALL_FONT_ID);  // the page number
  const auto perPage = static_cast<uint16_t>(std::max(1, (frame.content.height - kTop - footer) / lineHeight));
  const auto pages =
      static_cast<uint16_t>(std::max<size_t>(1, std::min<size_t>((wrapped.size() + perPage - 1) / perPage, 999)));
  RenderLock lock;
  lines.swap(wrapped);
  linesPerPage = perPage;
  pageCount = pages;
  page = std::min<uint16_t>(page, pageCount - 1);
}

uint8_t HighlightViewScreen::actionCount() const {
  if (!found) return 0;
  return pageCount > 1 ? 3 : 1;
}

const char* HighlightViewScreen::actionLabel(const uint8_t index) const {
  if (index + 1 == actionCount()) return tr(STR_DELETE);
  return index == 0 ? tr(STR_PIM_PREVIOUS) : tr(STR_PIM_NEXT);
}

bool HighlightViewScreen::actionEnabled(const uint8_t index) const {
  if (index + 1 == actionCount()) return true;
  return index == 0 ? page > 0 : page + 1 < pageCount;
}

void HighlightViewScreen::onAction(const uint8_t index) {
  if (index + 1 == actionCount()) {
    app.clearTapFlash();
    confirmAction(tr(STR_PIM_HIGHLIGHTS), tr(STR_PIM_DELETE_HIGHLIGHT_CONFIRM), tr(STR_DELETE),
                  [this] { deleteHighlight(); });
    return;
  }
  turnPage(index == 0 ? -1 : 1);
}

bool HighlightViewScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action != pim::ui::ButtonAction::Previous && action != pim::ui::ButtonAction::Next) return false;
  turnPage(action == pim::ui::ButtonAction::Next ? 1 : -1);
  return true;
}

void HighlightViewScreen::turnPage(const int delta) {
  const int next = std::clamp(page + delta, 0, pageCount - 1);
  if (next == page) return;
  {
    RenderLock lock;
    page = static_cast<uint16_t>(next);
  }
  app.clearTapFlash();
  requestUpdate();
}

void HighlightViewScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  if (!found) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    screen.target().text(content, tr(STR_PIM_HIGHLIGHT_GONE), style);
    return;
  }
  const int font = pim_text::fontFor(pim::ui::TextFont::Body);
  const int lineHeight = renderer.getLineHeight(font);
  const size_t first = static_cast<size_t>(page) * linesPerPage;
  const size_t end = std::min(lines.size(), first + linesPerPage);
  char line[kMaxLineBytes + 1];
  int y = content.y + kTop;
  for (size_t i = first; i < end; ++i, y += lineHeight) {
    const pim::ui::TextLine& at = lines[i];
    const size_t n = std::min<size_t>(at.length, kMaxLineBytes);
    std::copy(text.c_str() + at.start, text.c_str() + at.start + n, line);
    line[n] = '\0';
    renderer.drawText(font, content.x + kSide, y, line);
  }
  if (pageCount > 1) {
    char where[16];
    snprintf(where, sizeof(where), "%u/%u", static_cast<unsigned>(page + 1), static_cast<unsigned>(pageCount));
    const int w = renderer.getTextWidth(SMALL_FONT_ID, where);
    renderer.drawText(SMALL_FONT_ID, content.x + content.width - kSide - w,
                      content.y + content.height - renderer.getLineHeight(SMALL_FONT_ID), where);
  }
}

#endif  // CROSSPDA_PIM
