#if CROSSPDA_PIM

#include "BooksScreen.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Txt.h>
#include <Xtc.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "OpdsServerStore.h"
#include "PimNavigation.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kCoverHeight = 180;  // thumbnail height, cached per height by the book
constexpr int16_t kCoverMaxWidth = 140;
constexpr int16_t kTopHeight = kCoverHeight + 20;
constexpr int16_t kGap = 12;

}  // namespace

BooksScreen::BooksScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimScreen("PimBooks", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* BooksScreen::title() const { return tr(STR_PIM_BOOKS); }

void BooksScreen::onEnterScreen() {
  app.on(kRowAction, &BooksScreen::onRowEvent, this);
  RenderLock lock;
  hasOpds = OPDS_STORE.hasServers();
  hasPlugins = SETTINGS.pluginsEnabled != 0;
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {  // as Continue Reading picks it
    if (RecentBooksStore::isMissing(book)) continue;
    bookPath = book.path;
    bookTitle = book.title;
    bookAuthor = book.author;
    coverTemplate = book.coverBmpPath;
    coverPending = true;
    break;
  }
}

void BooksScreen::loop() {
  PimScreen::loop();
  if (coverPending && drawn) {
    coverPending = false;
    loadCover();
  }
}

void BooksScreen::loadCover() {
  // As CrossPoint's home (HomeActivity::loadRecentCovers): an empty cover
  // path means none, or one that failed before. The book object only derives
  // its cache paths unless the thumbnail is missing; one at a time, on the
  // heap (EPUB and XTC objects exceed the task stack), freed before returning.
  if (coverTemplate.empty()) return;
  std::string file = UITheme::getCoverThumbPath(coverTemplate, kCoverHeight);
  if (!Storage.exists(file.c_str())) {
    const auto showLoading = [this] {
      RenderLock lock;
      const auto popup = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
      GUI.fillPopupProgress(renderer, popup, 0);
    };
    bool made = false;
    if (FsHelpers::hasReflowableBookExtension(bookPath)) {
      auto epub = makeUniqueNoThrow<Epub>(bookPath, "/.crosspoint");
      if (!epub) {
        LOG_ERR("PIM", "OOM: Books cover");
        return;
      }
      if (Txt::isTxtOrMd(bookPath)) {
        const std::string companion = Txt::findCompanionCoverImage(bookPath);
        if (!companion.empty()) {
          showLoading();
          epub->setupCacheDir();
          made = Txt::convertCoverImageToBmp(companion, file, kCoverHeight);
        }
      } else {
        showLoading();
        made = epub->generateThumbBmpFromSource(kCoverHeight);
      }
    } else if (FsHelpers::hasXtcExtension(bookPath)) {
      auto xtc = makeUniqueNoThrow<Xtc>(bookPath, "/.crosspoint");
      if (!xtc) {
        LOG_ERR("PIM", "OOM: Books cover");
        return;
      }
      if (xtc->load()) {
        showLoading();
        made = xtc->generateThumbBmp(kCoverHeight);
      }
    }
    if (!made || !Storage.exists(file.c_str())) {
      // Not tried again on the next visit, as CrossPoint's home.
      RECENT_BOOKS.updateBook(bookPath, bookTitle, bookAuthor, "");
      requestUpdate();  // clears the popup
      return;
    }
  }
  {
    RenderLock lock;
    coverFile = std::move(file);
  }
  requestUpdate();
}

bool BooksScreen::rowEnabled(const Row row) const {
  switch (row) {
    case kContinue:
      return !bookPath.empty();
    case kGetBooks:
      return hasOpds;
    case kPlugins:
      return hasPlugins;
    default:
      return true;
  }
}

void BooksScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const fui::ThemeTokens& theme = screen.theme();
  fui::DrawTarget& target = screen.target();
  const fui::Rect top = screen.take(fui::LayoutAnchor::Top, kTopHeight);
  const bool hasBook = !bookPath.empty();

  // The cover at the left, the title and author beside it.
  int16_t textX = static_cast<int16_t>(top.x + kGap);
  if (!coverFile.empty()) {
    HalFile file;
    if (Storage.openFileForRead("PIM", coverFile, file)) {
      Bitmap bitmap(file);
      if (bitmap.parseHeaders() == BmpReaderError::Ok) {
        const int width = std::min<int>(bitmap.getWidth(), kCoverMaxWidth);
        renderer.drawBitmap(bitmap, top.x + kGap, top.y + 10, width, kCoverHeight);
        renderer.drawRect(top.x + kGap, top.y + 10, width, std::min<int>(bitmap.getHeight(), kCoverHeight));
        textX = static_cast<int16_t>(top.x + kGap + width + kGap);
      }
    }
  }
  const auto textWidth = static_cast<int16_t>(top.right() - kGap - textX);
  fui::TextStyle titleStyle = theme.bodyText;
  titleStyle.bold = true;
  titleStyle.maxLines = 3;
  const int16_t line = target.lineHeight(titleStyle.font);
  if (hasBook) {
    target.text(fui::Rect{textX, static_cast<int16_t>(top.y + 14), textWidth, static_cast<int16_t>(line * 3)},
                bookTitle.empty() ? tr(STR_LIBRARY_UNKNOWN_TITLE) : bookTitle.c_str(), titleStyle);
    fui::TextStyle authorStyle = theme.bodyText;
    authorStyle.maxLines = 2;
    target.text(
        fui::Rect{textX, static_cast<int16_t>(top.y + 14 + line * 3 + 6), textWidth, static_cast<int16_t>(line * 2)},
        bookAuthor.c_str(), authorStyle);
  } else {
    target.text(fui::Rect{textX, static_cast<int16_t>(top.y + 14), textWidth, line}, tr(STR_LIBRARY_NO_OPENED),
                theme.bodyText);
  }
  target.fill(fui::Rect{content.x, static_cast<int16_t>(top.bottom() - 1), content.width, 1},
              fui::Paint::solid(fui::Color::LightGray));

  static const StrId kLabels[kRowCount] = {
      StrId::STR_CONTINUE_READING, StrId::STR_LIBRARY,       StrId::STR_BOOKMARKS, StrId::STR_PIM_HIGHLIGHTS,
      StrId::STR_PIM_TRANSFER,     StrId::STR_PIM_GET_BOOKS, StrId::STR_PLUGINS};
  fui::ListItem items[kRowCount];
  for (uint8_t i = 0; i < kRowCount; ++i) {
    items[i].label = I18n::getInstance().get(kLabels[i]);
    items[i].actionValue = static_cast<int16_t>(i);
    items[i].enabled = rowEnabled(static_cast<Row>(i));
  }
  fui::ListProps props;
  props.items = items;
  props.count = kRowCount;
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = theme.bodyText;
  props.rowHeight = pim::ui::kMinTouchSize;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.list(props, static_cast<int16_t>(pim::ui::kMinTouchSize * kRowCount));
  // The SDK draws disabled labels black on this renderer: grey them here.
  for (uint8_t i = 0; i < kRowCount; ++i) {
    if (items[i].enabled) continue;
    greyOut(fui::Rect{content.x, static_cast<int16_t>(top.bottom() + pim::ui::kMinTouchSize * i), content.width,
                      pim::ui::kMinTouchSize});
  }
}

void BooksScreen::openRow(const Row row) {
  if (!rowEnabled(row)) return;
  app.clearTapFlash();  // every row leaves this screen
  switch (row) {
    case kLibrary:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenLibrary);
      return;
    case kBookmarks:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenBookmarks);
      return;
    case kHighlights:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenHighlights);
      return;
    default:
      break;
  }
  PimNavigation::markReturn();  // the rest leave the organiser; leaving them comes back here
  switch (row) {
    case kContinue:
      activityManager.goToReader(bookPath);
      return;
    case kTransfer:
      activityManager.goToFileTransfer();
      return;
    case kGetBooks:
      activityManager.goToBrowser();  // as CrossPoint's home
      return;
    case kPlugins:
      activityManager.goToPlugins();
      return;
    default:
      return;
  }
}

void BooksScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<BooksScreen*>(user);
  if (event.value < 0 || event.value >= kRowCount) return;
  self->openRow(static_cast<Row>(event.value));
}

#endif  // CROSSPDA_PIM
