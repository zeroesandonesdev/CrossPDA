#if CROSSPDA_PIM

#include "BooksScreen.h"

#include <I18n.h>

#include "CrossPointSettings.h"
#include "OpdsServerStore.h"
#include "PimNavigation.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kContinueHeight = 80;  // Continue Reading and the book's title under it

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
    break;
  }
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
  static const StrId kLabels[kRowCount] = {
      StrId::STR_CONTINUE_READING, StrId::STR_LIBRARY,       StrId::STR_BOOKMARKS, StrId::STR_PIM_HIGHLIGHTS,
      StrId::STR_PIM_TRANSFER,     StrId::STR_PIM_GET_BOOKS, StrId::STR_PLUGINS};
  fui::ListItem items[kRowCount];
  for (uint8_t i = 0; i < kRowCount; ++i) {
    items[i].label = I18n::getInstance().get(kLabels[i]);
    items[i].actionValue = static_cast<int16_t>(i);
    items[i].enabled = rowEnabled(static_cast<Row>(i));
  }
  // The last book's title under Continue Reading, smaller and not bold.
  const bool hasBook = !bookPath.empty();
  items[kContinue].subtitle = !hasBook            ? tr(STR_LIBRARY_NO_OPENED)
                              : bookTitle.empty() ? tr(STR_LIBRARY_UNKNOWN_TITLE)
                                                  : bookTitle.c_str();
  fui::ListProps props;
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = theme.bodyText;
  props.subtitleText = theme.smallText;
  props.subtitleText.maxLines = 1;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  // Continue Reading as a list of its own, for its taller row.
  props.items = items;
  props.count = 1;
  props.rowHeight = kContinueHeight;
  screen.list(props, kContinueHeight);
  screen.target().fill(fui::Rect{content.x, static_cast<int16_t>(content.y + kContinueHeight - 1), content.width, 1},
                       fui::Paint::solid(fui::Color::LightGray));
  props.items = items + 1;
  props.count = kRowCount - 1;
  props.rowHeight = pim::ui::kMinTouchSize;
  screen.list(props, static_cast<int16_t>(pim::ui::kMinTouchSize * (kRowCount - 1)));
  // The SDK draws disabled labels black on this renderer: grey them here.
  for (uint8_t i = 0; i < kRowCount; ++i) {
    if (items[i].enabled) continue;
    const auto y =
        static_cast<int16_t>(i == 0 ? content.y : content.y + kContinueHeight + pim::ui::kMinTouchSize * (i - 1));
    greyOut(fui::Rect{content.x, y, content.width, i == 0 ? kContinueHeight : pim::ui::kMinTouchSize});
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
