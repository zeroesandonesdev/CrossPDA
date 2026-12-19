#if CROSSPDA_PIM

#include "LibraryScreen.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryFormat.h>
#include <Logging.h>
#include <Memory.h>
#include <PimAgenda.h>
#include <Txt.h>
#include <Utf8.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <string_view>

#include "CrossPointSettings.h"
#include "PimNavigation.h"
#include "PimService.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
using pim::ui::LibraryRow;
using pim::ui::LibraryView;

namespace {

// Whether every word of `text` fits `width` in `style` (so wrapping never
// breaks one).
bool wordsFit(fui::DrawTarget& target, const fui::TextStyle& style, const char* text, const int16_t width) {
  char word[64];
  size_t length = 0;
  for (const char* p = text;; ++p) {
    if (*p == ' ' || *p == '\0') {
      word[length] = '\0';
      if (length > 0 && target.measureText(style.font, word, style).width > width) return false;
      length = 0;
      if (*p == '\0') return true;
    } else if (length + 1 < sizeof(word)) {
      word[length++] = *p;
    }
  }
}

enum LibraryAction : uint8_t { kSync, kSearch };
constexpr uint8_t kRuleWidth = 2;
// Covers view. One thumbnail height, so each book's cover is made once and
// drawn at its size (rescaling a dithered thumbnail aliases badly).
constexpr int16_t kThumbHeight = 200;
constexpr int16_t kCellPad = 6;
constexpr int16_t kTitleLines = 2;
constexpr uint8_t kMaxFailed = 64;

// Books whose cover could not be made, by path hash, until restart: making
// one can take a second or more, so a book without one isn't tried on every
// visit. PSRAM; at most kMaxFailed entries (512 B).
pim::PVector<size_t>& failedCovers() {
  static pim::PVector<size_t> failed;
  return failed;
}

size_t pathHash(const pim::PString& path) {
  return std::hash<std::string_view>{}(std::string_view(path.c_str(), path.size()));
}

LibraryView viewOf(const int64_t anchor) {
  const auto view = static_cast<uint8_t>(anchor & 0xFF);
  return view < pim::ui::kLibraryViewCount ? static_cast<LibraryView>(view) : LibraryView::Recent;
}

}  // namespace

LibraryScreen::LibraryScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const int64_t anchor)
    : PimListScreen("PimLibrary", renderer, mappedInput, pim::ui::AppSlot::Today),
      restoredPart(anchor > 0 ? static_cast<uint16_t>((anchor >> 8) & 0xFFFF) : 0),
      view(anchor > 0 ? viewOf(anchor) : LibraryView::Recent) {}

const char* LibraryScreen::title() const { return query.empty() ? tr(STR_LIBRARY) : searchTitle; }

const char* LibraryScreen::emptyText() const {
  if (indexFailed) return tr(STR_LIBRARY_EMPTY);
  if (!query.empty()) return tr(STR_LIBRARY_NO_RESULTS);
  if (view == LibraryView::Read) return tr(STR_PIM_NO_READ_BOOKS);
  if (view == LibraryView::Recent && SETTINGS.libraryRecentOpenedOnly != 0) return tr(STR_LIBRARY_NO_OPENED);
  return tr(STR_LIBRARY_EMPTY);
}

const char* LibraryScreen::actionLabel(const uint8_t index) const {
  return index == kSync ? tr(STR_PIM_SYNC) : tr(STR_SEARCH);
}

const char* LibraryScreen::pickerLabel() const { return covers ? tr(STR_PIM_VIEW_COVERS) : tr(STR_PIM_VIEW_LIST); }

// One tap switches, keeping the first book shown on screen. A failed save
// still switches; the next switch tries again.
void LibraryScreen::onNotebookPicker() {
  app.clearTapFlash();
  {
    RenderLock lock;
    covers = !covers;
  }
  pim::ui::ItemSettings items = PIM_SERVICE.settings().items;
  items.libraryCovers = covers;
  if (!PIM_SERVICE.setItems(items)) LOG_ERR("PIM", "Library view not saved");
  const uint8_t size = perPage();
  uint16_t wanted = 0;
  for (;;) {
    const pim::ui::AgendaPart at = pim::ui::agendaPart(rows.size(), size, wanted);
    if (pageFirst < at.first + at.count || at.more == 0) break;
    ++wanted;
  }
  showPart(wanted);
}

uint8_t LibraryScreen::perPage() const {
  if (!covers) return rowsPerPage();
  const pim::ui::CoverGrid cells = grid();
  return static_cast<uint8_t>(cells.columns * cells.rows);
}

pim::ui::CoverGrid LibraryScreen::grid() const {
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  return pim::ui::coverGrid(frame.content.width, static_cast<int16_t>(frame.content.height - reservedBottom()));
}

void LibraryScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  {
    RenderLock lock;
    covers = PIM_SERVICE.settings().items.libraryCovers;  // before the first page is read
  }
  app.on(kViewAction, &LibraryScreen::onViewEvent, this);
  openIndex(false);
}

void LibraryScreen::loop() {
  PimListScreen::loop();
  // Not while leaving or over a popup: making a cover holds the screen a
  // second or more, which would delay the change or eat a short press.
  if (activityManager.hasPendingChange() || popupShown()) return;
  makeNextCover();
}

void LibraryScreen::findCover(PageRow& row) {
  // As CrossPoint's home (HomeActivity::loadGridCover): the book object only
  // derives its cache path here, one at a time on the heap (EPUB and XTC
  // objects exceed the task stack), freed before returning.
  row.cover = Cover::None;
  if (row.path.empty()) return;
  const std::string path(row.path.c_str(), row.path.size());
  std::string thumb;
  if (FsHelpers::hasReflowableBookExtension(path)) {
    // A text book has a cover only from an image beside it; looked for when made.
    auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint");
    if (!epub) return;
    thumb = epub->getThumbBmpPath(kThumbHeight);
  } else if (FsHelpers::hasXtcExtension(path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
    if (!xtc) return;
    thumb = xtc->getThumbBmpPath(kThumbHeight);
  } else {
    return;  // no cover in this format
  }
  row.thumb = thumb.c_str();
  if (Storage.exists(thumb.c_str())) {
    row.cover = Cover::Ready;  // an empty file marks "no cover": drawn as the title box
    return;
  }
  const pim::PVector<size_t>& failed = failedCovers();
  if (std::find(failed.begin(), failed.end(), pathHash(row.path)) != failed.end()) return;
  row.cover = Cover::Unknown;
}

void LibraryScreen::makeNextCover() {
  if (!covers || !rowsReady()) return;
  size_t at = 0;
  while (at < page.size() && page[at].cover != Cover::Unknown) ++at;
  if (at == page.size()) return;
  const std::string path(page[at].path.c_str(), page[at].path.size());
  bool made = false;
  {
    // The card to itself while the cover is made, as the library walk: the
    // render task's SD fonts read it while drawing. A second or so.
    RenderLock lock;
    if (FsHelpers::hasReflowableBookExtension(path)) {
      auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint");
      if (!epub) {
        LOG_ERR("PIM", "OOM: Library cover");
      } else if (Txt::isTxtOrMd(path)) {
        const std::string companion = Txt::findCompanionCoverImage(path);
        if (!companion.empty()) {
          epub->setupCacheDir();
          made = Txt::convertCoverImageToBmp(companion, epub->getThumbBmpPath(kThumbHeight), kThumbHeight);
        }
      } else {
        made = epub->generateThumbBmpFromSource(kThumbHeight);
      }
    } else if (FsHelpers::hasXtcExtension(path)) {
      auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
      if (!xtc) {
        LOG_ERR("PIM", "OOM: Library cover");
      } else if (xtc->load()) {
        made = xtc->generateThumbBmp(kThumbHeight);
      }
    }
    made = made && Storage.exists(page[at].thumb.c_str());
    page[at].cover = made ? Cover::Ready : Cover::None;
  }
  if (!made) {
    pim::PVector<size_t>& failed = failedCovers();
    if (failed.size() >= kMaxFailed) failed.erase(failed.begin());
    failed.push_back(pathHash(page[at].path));
  }
  requestUpdate();
}

void LibraryScreen::onExit() {
  index.close();
  PimListScreen::onExit();
}

void LibraryScreen::openIndex(const bool refresh) {
  const bool entering = !refresh;
  // As CrossPoint's Library: prune missing recent books before the index
  // is opened, and refresh when the index is missing, stale, or built with
  // the other metadata setting. The walk holds RenderLock: the render task's
  // SD fonts read the card while drawing, and the walk needs it to itself.
  index.close();
  if (RECENT_BOOKS.pruneMissing()) RECENT_BOOKS.saveToFile();
  const bool opened = openFreshIndex(renderer, index, refresh);
  {
    RenderLock lock;
    indexFailed = !opened;
  }
  if (!opened) LOG_ERR("PIM", "Library index not opened");
  show(view, entering);
}

bool LibraryScreen::openFreshIndex(GfxRenderer& renderer, library::LibraryIndexFile& index, const bool refresh) {
  const bool readMetadata = SETTINGS.libraryUseMetadata != 0;
  if (!refresh && !library::isLibraryIndexDirty() && index.open(library::libraryIndexPath()) &&
      index.header().metadataEnabled == readMetadata) {
    return true;
  }
  index.close();
  RenderLock lock;
  GUI.drawPopup(renderer, tr(STR_LIBRARY_REBUILDING));
  library::BuildStats stats;
  if (!library::buildLibraryIndex("/", stats, readMetadata)) LOG_ERR("PIM", "Library refresh failed");
  return index.open(library::libraryIndexPath());
}

library::SortOrder LibraryScreen::sortOrder() const {
  switch (pim::ui::libraryOrder(view, !query.empty())) {
    case pim::ui::LibraryOrder::Recent:
      return library::SortOrder::RecentDesc;
    case pim::ui::LibraryOrder::Author:
      return library::SortOrder::AuthorAsc;
    default:
      return library::SortOrder::TitleAsc;
  }
}

void LibraryScreen::show(const LibraryView to, const bool restorePart) {
  {
    RenderLock lock;
    view = to;
    query.clear();
  }
  const uint16_t total = index.isOpen() ? index.bookCount() : 0;
  pim::PVector<LibraryRow> loaded;
  if (to == LibraryView::Recent) {
    // The opened books (CrossPoint's recent books) first: each one's row in
    // the index, so it isn't listed twice.
    const auto& books = RECENT_BOOKS.getBooks();
    size_t opened = std::min<size_t>(books.size(), RecentBooksStore::MAX_RECENT_BOOKS);
    uint16_t openedAsc[RecentBooksStore::MAX_RECENT_BOOKS];
    std::fill(openedAsc, openedAsc + opened, pim::ui::kNotInLibrary);
    if (opened > 0 && index.isOpen()) {
      library::BookIdentity identities[RecentBooksStore::MAX_RECENT_BOOKS];
      for (size_t i = 0; i < opened; ++i) {
        identities[i].pathHash = library::clixPathHash(books[i].path.data(), books[i].path.size());
        identities[i].fileSize = 0;  // hash only: the size is just a prefilter
      }
      if (!index.recentRowsFor(identities, opened, openedAsc)) {
        // As CrossPoint's Library: without the match the opened books would
        // be listed twice, so they are left out.
        LOG_ERR("PIM", "Recent books not matched");
        opened = 0;
      }
    }
    loaded = pim::ui::recentLibraryRows(openedAsc, opened, total, SETTINGS.libraryRecentOpenedOnly == 0);
  } else if (to == LibraryView::Read) {
    // Finished books moved to the Read folder: one pass over the index.
    library::ClixRecord record;
    std::string path;  // reused: one allocation for the pass
    for (uint16_t row = 0; row < total; ++row) {
      path.clear();
      const uint16_t ordinal = index.ordinalForRow(library::SortOrder::TitleAsc, row);
      if (ordinal == 0xFFFF || !index.readRecord(ordinal, record) || !index.readPath(record, path)) continue;
      if (!pim::ui::inReadFolder(path.c_str())) continue;
      LibraryRow next;
      next.value = row;
      loaded.push_back(next);
    }
  } else {
    loaded = pim::ui::sortedLibraryRows(total);
  }
  setRows(std::move(loaded), restorePart ? restoredPart : 0);
}

void LibraryScreen::search(const pim::PString& text) {
  {
    RenderLock lock;
    query = text;
    // Room for the quotes; a character is not cut in half.
    const int room = std::min<int>(static_cast<int>(query.size()), static_cast<int>(sizeof(searchTitle)) - 3);
    const int length = utf8SafeTruncateBuffer(query.c_str(), room);
    snprintf(searchTitle, sizeof(searchTitle), "\"%.*s\"", length, query.c_str());
  }
  pim::PVector<LibraryRow> loaded;
  const uint16_t total = index.isOpen() ? index.bookCount() : 0;
  library::ClixRecord record;
  std::string title;  // reused: one allocation each for the pass
  std::string author;
  for (uint16_t row = 0; row < total; ++row) {
    title.clear();
    author.clear();
    const uint16_t ordinal = index.ordinalForRow(library::SortOrder::TitleAsc, row);
    if (ordinal == 0xFFFF || !index.readRecord(ordinal, record)) continue;
    if (!index.readTitle(record, title) || title.empty()) index.readName(record, title);
    index.readAuthor(record, author);
    if (!pim::ui::libraryMatches(title.c_str(), author.c_str(), text.c_str())) continue;
    LibraryRow next;
    next.value = row;
    loaded.push_back(next);
  }
  setRows(std::move(loaded), 0);
}

void LibraryScreen::setRows(pim::PVector<LibraryRow>&& loaded, const uint16_t wanted) {
  {
    RenderLock lock;
    rows.swap(loaded);  // the old rows are freed after the lock
  }
  showPart(wanted);
}

void LibraryScreen::showPart(const uint16_t wanted) {
  const uint8_t perPage = this->perPage();
  pim::ui::AgendaPart at = pim::ui::agendaPart(rows.size(), perPage, wanted);
  // agendaPart() stops at the last page; count which one that is.
  uint16_t shown = 0;
  while (shown < wanted && pim::ui::agendaPart(rows.size(), perPage, shown).more > 0) ++shown;
  pim::PVector<PageRow> loaded;
  loaded.reserve(at.count);
  std::string text;  // reused across the page's rows
  for (size_t i = at.first; i < at.first + at.count; ++i) {
    PageRow row;
    if (!readRow(rows[i], row, text)) LOG_ERR("PIM", "Library row %u not read", static_cast<unsigned>(i));
    if (covers) findCover(row);
    loaded.push_back(std::move(row));
  }
  {
    RenderLock lock;
    page.swap(loaded);
    part = shown;
    pageFirst = at.first;
    earlier = at.earlier;
    moreText[0] = '\0';
    if (at.more > 0) snprintf(moreText, sizeof(moreText), tr(STR_PIM_MORE_FORMAT), static_cast<unsigned>(at.more));
    listTop = 0;
    rowsChanged();
  }
  if (!PIM_SERVICE.history().empty()) {  // Back returns to this view and page
    pim::ui::ScrollAnchor anchor;
    anchor.time = libraryAnchor(view, shown);
    PIM_SERVICE.history().setAnchor(anchor);
  }
  app.clearTapFlash();
  requestUpdate();
}

bool LibraryScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action == pim::ui::ButtonAction::Previous) {
    if (part > 0) showPart(static_cast<uint16_t>(part - 1));
    return true;
  }
  if (action == pim::ui::ButtonAction::Next) {
    if (moreText[0] != '\0') showPart(static_cast<uint16_t>(part + 1));
    return true;
  }
  return PimListScreen::onButtonAction(action);
}

bool LibraryScreen::readRow(const LibraryRow& row, PageRow& out, std::string& text) {
  // Names come from the index for every book in it, so a book reads the same
  // in each view (CrossPoint's rule: its title, else its file name).
  uint16_t indexRow = row.value;
  library::SortOrder order = sortOrder();
  if (row.opened) {
    const auto& books = RECENT_BOOKS.getBooks();
    if (row.value >= books.size()) return false;
    const RecentBook& book = books[row.value];
    out.path = book.path.c_str();
    if (row.indexRow == pim::ui::kNotInLibrary) {
      out.title = book.title.c_str();
      out.author = book.author.c_str();
      return true;
    }
    indexRow = row.indexRow;
    order = library::SortOrder::RecentDesc;
  }
  library::ClixRecord record;
  const uint16_t ordinal = index.ordinalForRow(order, indexRow);
  if (ordinal == 0xFFFF || !index.readRecord(ordinal, record)) return false;
  text.clear();
  if (!index.readTitle(record, text) || text.empty()) index.readName(record, text);
  out.title = text.c_str();
  text.clear();
  if (index.readAuthor(record, text)) out.author = text.c_str();
  if (row.opened) return true;
  text.clear();
  if (!index.readPath(record, text)) return false;
  out.path = text.c_str();
  return true;
}

uint32_t LibraryScreen::listCount() const {
  return static_cast<uint32_t>(page.size()) + (earlier ? 1 : 0) + (moreText[0] != '\0' ? 1 : 0);
}

void LibraryScreen::fillRow(const uint32_t index, fui::ListItem& item) const {
  uint32_t book = index;
  if (earlier) {
    if (index == 0) {
      item.label = tr(STR_PIM_EARLIER);
      return;
    }
    book = index - 1;
  }
  if (book >= page.size()) {
    item.label = moreText;
    return;
  }
  // One line per book, so every row is the same height; the Author view
  // shows the author, its sort key, at the right.
  const PageRow& row = page[book];
  item.label = row.title.empty() ? tr(STR_LIBRARY_UNKNOWN_TITLE) : row.title.c_str();
  if (view == LibraryView::Author && query.empty() && !row.author.empty()) item.value = row.author.c_str();
}

void LibraryScreen::onRow(const uint32_t index) {
  if (earlier && index == 0) {
    showPart(static_cast<uint16_t>(part - 1));
    return;
  }
  const uint32_t book = earlier ? index - 1 : index;
  if (book >= page.size()) {
    showPart(static_cast<uint16_t>(part + 1));
    return;
  }
  const pim::PString& path = page[book].path;
  if (path.empty()) return;
  app.clearTapFlash();
  PimNavigation::markReturn();  // leaving the book comes back to this page
  activityManager.goToReader(std::string(path.c_str()));
}

pim::RecordId LibraryScreen::rowId(const uint32_t index) const {
  // Not a record; the history keeps the page in the anchor's time.
  pim::RecordId id{};
  id[0] = static_cast<uint8_t>(index & 0xFF);
  id[1] = static_cast<uint8_t>(index >> 8);
  id[15] = 0xB0;  // never the zero id
  return id;
}

void LibraryScreen::onAction(const uint8_t action) {
  app.clearTapFlash();
  if (action == kSync) {
    openIndex(true);
    return;
  }
  // The library needs no organiser store.
  askSearchText(query, [this](const pim::PString& text) { search(text); }, false);
}

void LibraryScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  if (covers && listCount() > 0) {
    buildCovers(screen, fui::Rect{content.x, content.y, content.width,
                                  static_cast<int16_t>(content.height - reservedBottom())});
  } else {
    PimListScreen::buildContent(screen, content);
  }
  // The view row: the four views across the full width.
  const fui::Rect row{content.x, static_cast<int16_t>(content.bottom() - pim::ui::kMinTouchSize), content.width,
                      pim::ui::kMinTouchSize};
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.selected.background = fui::Paint::solid(fui::Color::Black);
  styles.selected.foreground = fui::Paint::solid(fui::Color::White);
  styles.active = styles.selected;
  static const StrId kViewLabels[pim::ui::kLibraryViewCount] = {
      StrId::STR_LIBRARY_TAB_RECENT, StrId::STR_LIBRARY_TAB_TITLE, StrId::STR_LIBRARY_TAB_AUTHOR,
      StrId::STR_PIM_READ_VIEW};
  for (uint8_t i = 0; i < pim::ui::kLibraryViewCount; ++i) {
    const auto x = static_cast<int16_t>(row.x + row.width * i / pim::ui::kLibraryViewCount);
    const auto right = static_cast<int16_t>(row.x + row.width * (i + 1) / pim::ui::kLibraryViewCount);
    fui::ButtonProps button;
    button.label = I18n::getInstance().get(kViewLabels[i]);
    button.action = kViewAction;
    button.value = static_cast<int16_t>(i);
    button.state = query.empty() && static_cast<uint8_t>(view) == i ? fui::StateSelected : fui::StateNormal;
    button.styles = styles;
    button.borderEdges = fui::EdgesNone;
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.text.font = screen.theme().fontBody;
    button.text.align = fui::TextAlign::Center;
    screen.button(button, fui::Rect{x, static_cast<int16_t>(row.y + kRuleWidth), static_cast<int16_t>(right - x),
                                    static_cast<int16_t>(row.height - kRuleWidth)});
  }
  screen.target().fill(fui::Rect{row.x, row.y, row.width, kRuleWidth}, fui::Paint::solid(fui::Color::Black));
}

void LibraryScreen::buildCovers(UiScreen& screen, const fui::Rect area) {
  const fui::ThemeTokens& theme = screen.theme();
  fui::DrawTarget& target = screen.target();
  const pim::ui::CoverGrid cells = grid();
  fui::StyleSet styles;  // as the Launcher's tiles: grey while pressed, drawn over below
  styles.explicitlySet = true;
  styles.normal.foreground = fui::Paint::solid(fui::Color::Black);
  styles.active.background = fui::Paint::solid(fui::Color::LightGray);
  styles.active.foreground = styles.normal.foreground;
  fui::TextStyle titleStyle = theme.smallText;
  titleStyle.align = fui::TextAlign::Center;
  titleStyle.maxLines = kTitleLines;
  const int16_t titleHeight = static_cast<int16_t>(target.lineHeight(titleStyle.font) * kTitleLines);
  fui::TextStyle boxStyle = theme.bodyText;
  boxStyle.align = fui::TextAlign::Center;
  boxStyle.maxLines = 6;
  const int16_t bodyLine = target.lineHeight(boxStyle.font);
  const uint32_t count = std::min<uint32_t>(listCount(), static_cast<uint32_t>(cells.columns) * cells.rows);
  for (uint32_t i = 0; i < count; ++i) {
    const auto column = static_cast<int16_t>(i % cells.columns);
    const auto line = static_cast<int16_t>(i / cells.columns);
    const auto x = static_cast<int16_t>(area.x + area.width * column / cells.columns);
    const auto right = static_cast<int16_t>(area.x + area.width * (column + 1) / cells.columns);
    const auto y = static_cast<int16_t>(area.y + area.height * line / cells.rows);
    const auto bottom = static_cast<int16_t>(area.y + area.height * (line + 1) / cells.rows);
    const fui::Rect cell{x, y, static_cast<int16_t>(right - x), static_cast<int16_t>(bottom - y)};
    fui::ButtonProps button;  // the cell's tap; a book cell's value is its row, as the list's
    button.action = kRowAction;
    button.value = static_cast<int16_t>(i);
    button.styles = styles;
    button.borderEdges = fui::EdgesNone;
    button.minTouchSize = pim::ui::kMinTouchSize;
    screen.button(button, cell);
    const fui::Rect inner{static_cast<int16_t>(cell.x + kCellPad), static_cast<int16_t>(cell.y + kCellPad),
                          static_cast<int16_t>(cell.width - kCellPad * 2),
                          static_cast<int16_t>(cell.height - kCellPad * 2)};
    const fui::Rect middle{inner.x, static_cast<int16_t>(inner.y + (inner.height - bodyLine) / 2), inner.width,
                           bodyLine};
    // Earlier and "N more" turn the page, as the list's rows do.
    uint32_t book = i;
    if (earlier) {
      if (i == 0) {
        target.text(middle, tr(STR_PIM_EARLIER), boxStyle);
        continue;
      }
      book = i - 1;
    }
    if (book >= page.size()) {
      target.text(middle, moreText, boxStyle);
      continue;
    }
    const PageRow& row = page[book];
    const char* title = row.title.empty() ? tr(STR_LIBRARY_UNKNOWN_TITLE) : row.title.c_str();
    const fui::Rect coverBox{inner.x, inner.y, inner.width, static_cast<int16_t>(inner.height - titleHeight - 4)};
    bool drawn = false;
    if (row.cover == Cover::Ready) {
      HalFile file;
      if (Storage.openFileForRead("PIM", row.thumb.c_str(), file)) {
        Bitmap bitmap(file);
        if (bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.getWidth() > 0 && bitmap.getHeight() > 0) {
          // As drawBitmap fits it: scaled down by the smaller ratio, never up,
          // so the frame and the centring match the drawn image.
          const float scale = std::min({1.0f, static_cast<float>(coverBox.width) / bitmap.getWidth(),
                                        static_cast<float>(coverBox.height) / bitmap.getHeight()});
          const int width = std::max(1, static_cast<int>(bitmap.getWidth() * scale));
          const int height = std::max(1, static_cast<int>(bitmap.getHeight() * scale));
          const int left = coverBox.x + (coverBox.width - width) / 2;
          renderer.drawBitmap(bitmap, left, coverBox.y, width, height);
          renderer.drawRect(left, coverBox.y, width, height);
          drawn = true;
        }
      }
    }
    if (drawn) {
      fui::TextStyle under = titleStyle;
      if (!wordsFit(target, under, title, inner.width)) under.maxLines = 1;  // never broken mid-word
      target.text(fui::Rect{inner.x, static_cast<int16_t>(inner.bottom() - titleHeight), inner.width, titleHeight},
                  title, under);
      continue;
    }
    // No cover (yet): a box with the title, the cell's full height. A word
    // too wide for it tries the small font, then ends in "..." on one line,
    // rather than being broken.
    renderer.drawRect(inner.x, inner.y, inner.width, inner.height);
    const auto textTop = static_cast<int16_t>(inner.y + inner.height / 3);
    const auto textWidth = static_cast<int16_t>(inner.width - 8);
    fui::TextStyle box = boxStyle;
    if (!wordsFit(target, box, title, textWidth)) {
      box.font = theme.smallText.font;
      if (!wordsFit(target, box, title, textWidth)) box.maxLines = 1;
    }
    target.text(fui::Rect{static_cast<int16_t>(inner.x + 4), textTop, textWidth,
                          static_cast<int16_t>(inner.bottom() - 4 - textTop)},
                title, box);
  }
}

void LibraryScreen::onViewEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<LibraryScreen*>(user);
  if (event.value < 0 || event.value >= pim::ui::kLibraryViewCount) return;
  self->show(static_cast<LibraryView>(event.value));
}

#endif  // CROSSPDA_PIM
