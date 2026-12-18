#if CROSSPDA_PIM

#include "BookmarksScreen.h"

#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "LibraryScreen.h"
#include "PimDeviceTime.h"
#include "PimNavigation.h"
#include "PimService.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"
#include "util/BookmarkFile.h"
#include "util/BookmarkUtil.h"

namespace fui = freeink::ui;

namespace {

enum BookmarksAction : uint8_t { kPrevious, kNext };
constexpr size_t kNameSize = 256;

// The names of the files in CrossPoint's bookmarks folder, sorted.
pim::PVector<pim::PString> bookmarkFileNames() {
  pim::PVector<pim::PString> names;
  HalFile dir = Storage.open(BookmarkUtil::getBookmarksDir().c_str());
  if (!dir || !dir.isDirectory()) return names;
  char name[kNameSize];
  for (HalFile file = dir.openNextFile(); file; file = dir.openNextFile()) {
    if (file.isDirectory()) continue;
    file.getName(name, sizeof(name));
    names.emplace_back(name);
  }
  std::sort(names.begin(), names.end());
  return names;
}

// Whether `names` holds the bookmark file name of the book at `path`.
bool hasBookmarkFile(const pim::PVector<pim::PString>& names, const std::string& path) {
  const std::string file = BookmarkUtil::getBookmarkPath(path);
  const size_t slash = file.find_last_of('/');
  const pim::PString name(file.c_str() + (slash == std::string::npos ? 0 : slash + 1));
  return std::binary_search(names.begin(), names.end(), name);
}

}  // namespace

BookmarksScreen::BookmarksScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimListScreen("PimBookmarks", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* BookmarksScreen::title() const { return tr(STR_BOOKMARKS); }

const char* BookmarksScreen::emptyText() const { return tr(STR_PIM_NO_BOOKMARKS); }

const char* BookmarksScreen::actionLabel(const uint8_t index) const {
  return index == kPrevious ? tr(STR_PIM_PREVIOUS) : tr(STR_PIM_NEXT);
}

bool BookmarksScreen::actionEnabled(const uint8_t index) const {
  if (index == kPrevious) return listTop > 0;
  return listTop + rowsPerPage() < listCount();
}

void BookmarksScreen::onAction(const uint8_t index) {
  onButtonAction(index == kPrevious ? pim::ui::ButtonAction::Previous : pim::ui::ButtonAction::Next);
}

void BookmarksScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  loadBookmarks();
}

void BookmarksScreen::loadBookmarks() {
  pim::PVector<Book> loadedBooks;
  pim::PVector<pim::ui::BookmarkBook> loadedGroups;
  const pim::PVector<pim::PString> names = bookmarkFileNames();

  // The books whose bookmark files are there: CrossPoint's recent books, then
  // the library index (a file name can't be turned back into its book's path).
  pim::PVector<pim::PString> paths;
  pim::PVector<pim::PString> titles;
  const auto add = [&](const std::string& path, const std::string& title) {
    if (names.empty() || !hasBookmarkFile(names, path)) return;
    const pim::PString key(path.c_str());
    if (std::find(paths.begin(), paths.end(), key) != paths.end()) return;
    paths.push_back(key);
    titles.emplace_back(title.c_str());
  };
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) add(book.path, book.title);
  if (!names.empty()) {
    // A few hundred bytes for the open index, freed when this returns.
    auto index = makeUniqueNoThrow<library::LibraryIndexFile>();
    // Rebuilt first when dirty, so a moved book is found at its new path.
    if (index && LibraryScreen::openFreshIndex(renderer, *index, false)) {
      std::string path;
      std::string title;
      for (uint16_t ordinal = 0; ordinal < index->bookCount(); ++ordinal) {
        library::ClixRecord record;
        path.clear();
        title.clear();
        if (!index->readRecord(ordinal, record) || !index->readPath(record, path)) continue;
        if (!hasBookmarkFile(names, path)) continue;  // the title is read only for books with bookmarks
        if (!index->readTitle(record, title) || title.empty()) index->readName(record, title);
        add(path, title);
      }
    }
  }

  const pim_time::DeviceLocalTime time;
  const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
  std::vector<BookmarkEntry> entries;  // one book's at a time, as CrossPoint loads them
  for (size_t i = 0; i < paths.size(); ++i) {
    const std::string path(paths[i].c_str());
    if (!BookmarkFile::load(path, entries) || entries.empty()) continue;
    Book book;
    book.path = paths[i];
    pim::ui::BookmarkBook group;
    group.title = titles[i].empty() ? pim::PString(tr(STR_LIBRARY_UNKNOWN_TITLE)) : titles[i];
    book.marks.reserve(entries.size());
    for (const BookmarkEntry& entry : entries) {
      Mark mark;
      mark.label = entry.name.empty() ? entry.summary.c_str() : entry.name.c_str();
      mark.xpath = entry.xpath.c_str();
      mark.percentage = entry.percentage;
      mark.spine = entry.computedSpineIndex;
      mark.chapterPage = entry.computedChapterProgress;
      mark.chapterPages = entry.computedChapterPageCount;
      mark.hasOffset = entry.hasVisibleTextOffset;
      mark.offset = entry.visibleTextOffset;
      char where[16];
      pim::ui::bookmarkPlace(entry.computedChapterProgress, entry.computedChapterPageCount, entry.percentage,
                             tr(STR_PIM_PAGE_FORMAT), where, sizeof(where));
      char date[pim::ui::kDateTextSize] = "";
      if (entry.createdAt > 0) {
        uint32_t day = 0;
        uint16_t minute = 0;
        time.split(entry.createdAt * 1000, day, minute);
        pim::ui::formatDate(date, sizeof(date), day, pim::ui::DateStyle::DayMonth, order, pim::ui::kEnglishDateNames);
        group.newest = std::max(group.newest, entry.createdAt);
      }
      snprintf(mark.place, sizeof(mark.place), date[0] != '\0' ? "%s  %s" : "%s", where, date);
      book.marks.push_back(std::move(mark));
    }
    group.count = static_cast<uint16_t>(std::min<size_t>(book.marks.size(), UINT16_MAX));
    snprintf(book.count, sizeof(book.count), "%u", static_cast<unsigned>(group.count));
    loadedBooks.push_back(std::move(book));
    loadedGroups.push_back(std::move(group));
  }
  pim::PVector<pim::ui::BookmarkRow> loadedRows = pim::ui::bookmarkRows(loadedGroups);
  {
    RenderLock lock;  // the old lists are freed after the lock
    books.swap(loadedBooks);
    groups.swap(loadedGroups);
    rows.swap(loadedRows);
    rowsChanged(true);
  }
  requestUpdate();
}

void BookmarksScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  const pim::ui::BookmarkRow& row = rows[index];
  if (row.book >= books.size()) return;
  const Book& book = books[row.book];
  if (row.heading) {
    item.label = groups[row.book].title.c_str();
    item.value = book.count;
    item.bold = true;
    return;
  }
  if (row.mark >= book.marks.size()) return;
  const Mark& mark = book.marks[row.mark];
  item.label = mark.label.empty() ? tr(STR_UNNAMED) : mark.label.c_str();
  item.value = mark.place;
}

pim::RecordId BookmarksScreen::rowId(const uint32_t index) const {
  // Not a record: the row's place, so Back returns to its page.
  pim::RecordId id{};
  id[0] = static_cast<uint8_t>(index & 0xFF);
  id[1] = static_cast<uint8_t>(index >> 8);
  id[15] = 0xB1;  // never the zero id
  return id;
}

void BookmarksScreen::onRow(const uint32_t index) {
  if (index >= rows.size() || rows[index].book >= books.size()) return;
  const Book& book = books[rows[index].book];
  std::string path(book.path.c_str());
  app.clearTapFlash();
  PimNavigation::markReturn();  // leaving the book comes back here
  if (rows[index].heading || rows[index].mark >= book.marks.size()) {
    activityManager.goToReader(std::move(path));
    return;
  }
  // As the reader's bookmark list (EpubReaderBookmarksActivity::openSelectedBookmark).
  const Mark& mark = book.marks[rows[index].mark];
  ProgressChangeResult start;
  start.xpath = mark.xpath.c_str();
  start.percentage = mark.percentage;
  start.hasSavedProgress = true;
  start.hasVisibleTextOffset = mark.hasOffset;
  start.visibleTextOffset = mark.offset;
  start.spineIndex = mark.spine;  // the reader checks it against the book
  if (mark.chapterPages > 0 && mark.chapterPage < mark.chapterPages) {
    start.page = mark.chapterPage;
    start.totalPages = mark.chapterPages;
  }
  activityManager.goToReaderAt(std::move(path), start);
}

void BookmarksScreen::onRowLongPress(const uint32_t index) {
  if (index >= rows.size() || rows[index].heading) return;
  app.clearTapFlash();
  confirmAction(tr(STR_BOOKMARKS), tr(STR_CONFIRM_DELETE_BOOKMARK), tr(STR_DELETE),
                [this, index] { deleteBookmark(index); });
}

void BookmarksScreen::deleteBookmark(const uint32_t index) {
  if (index >= rows.size() || rows[index].heading || rows[index].book >= books.size()) return;
  const Book& book = books[rows[index].book];
  const uint16_t at = rows[index].mark;
  if (at >= book.marks.size()) return;
  const std::string path(book.path.c_str());
  std::vector<BookmarkEntry> entries;
  if (!BookmarkFile::load(path, entries)) return;
  // By its place in the file (several can share an empty xpath), if the file
  // is still the one listed.
  if (entries.size() != book.marks.size() || !(book.marks[at].xpath == entries[at].xpath.c_str())) {
    LOG_ERR("PIM", "Bookmark file changed; not deleted");
    loadBookmarks();
    return;
  }
  entries.erase(entries.begin() + at);
  // BookmarkFile::save records the deletion for CrossPoint Sync, as the reader's list does.
  if (!BookmarkFile::save(path, entries)) {
    LOG_ERR("PIM", "Bookmark not deleted");
    return;
  }
  loadBookmarks();
}

#endif  // CROSSPDA_PIM
