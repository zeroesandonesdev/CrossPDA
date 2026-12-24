#if CROSSPDA_NEWS

#include "NewsListScreen.h"

#include <I18n.h>
#include <Logging.h>

#include "NewsFetch.h"
#include "NewsStatus.h"
#include "activities/pim/PimEditorActivity.h"

namespace fui = freeink::ui;

namespace {

// Three lines of small text: a result names its failed feeds.
constexpr int16_t kStatusHeight = 72;
constexpr int16_t kStatusMargin = 8;

}  // namespace

void NewsListScreen::onEnterScreen() {
  PimListScreen::onEnterScreen();
  wasRunning = news_fetch::busy();
  updateStatus();
  reload();
}

void NewsListScreen::loop() {
  const bool running = news_fetch::busy();
  if (running) {
    const news_fetch::Progress progress = news_fetch::progress();
    if (!wasRunning || progress.feed != shownFeed || progress.feeds != shownFeeds) {
      shownFeed = progress.feed;
      shownFeeds = progress.feeds;
      updateStatus();
    }
  } else if (wasRunning) {
    updateStatus();
    reload();  // new articles, and read marks noted meanwhile
  }
  wasRunning = running;
  PimListScreen::loop();
}

void NewsListScreen::updateStatus() {
  pim::PString text;
  news_status::statusText(text);
  {
    RenderLock lock;
    status.swap(text);
    rowsChanged();  // the line takes room from the list
  }
  requestUpdate();
}

int16_t NewsListScreen::reservedBottom() const { return status.empty() ? 0 : kStatusHeight; }

void NewsListScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  PimListScreen::buildContent(screen, content);
  if (status.empty()) return;
  fui::TextStyle style = screen.theme().smallText;
  style.maxLines = 3;
  const fui::Rect line{static_cast<int16_t>(content.x + kStatusMargin),
                       static_cast<int16_t>(content.bottom() - kStatusHeight + kStatusMargin),
                       static_cast<int16_t>(content.width - 2 * kStatusMargin),
                       static_cast<int16_t>(kStatusHeight - 2 * kStatusMargin)};
  screen.target().text(line, status.c_str(), style);
}

const char* NewsListScreen::refreshLabel() const { return news_fetch::busy() ? tr(STR_CANCEL) : tr(STR_NEWS_REFRESH); }

void NewsListScreen::onRefresh() {
  app.clearTapFlash();
  if (news_fetch::busy()) {
    news_fetch::cancel();  // it ends at its next check; loop() then reads the rows again
    return;
  }
  news_status::startRefresh();
  updateStatus();
}

void NewsListScreen::afterChange(const news_shelf::Status result) {
  using news_shelf::Status;
  // Shown again when the card may have changed: a feed removed before its
  // files failed to go, or one changed meanwhile.
  if (result == Status::Ok || result == Status::NotFound || result == Status::WriteFailed) reload();
  if (result != Status::Ok) showMessage(tr(STR_NEWS_APP), news_status::shelfText(result));
}

void NewsListScreen::showChoices(const char* title, const char* headline, const char* const* labels, const int count,
                                 const int current, std::function<void(int)> onSelect) {
  app.clearTapFlash();
  {
    RenderLock lock;  // render() reads the popup's strings
    choicePopup().show(title, headline, labels, count, current, std::move(onSelect));
  }
  requestUpdate();
}

void NewsListScreen::typeText(const char* header, const std::string& start, const size_t maxLength,
                              const bool typingAids, std::function<void(const std::string*)> onText) {
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, header, start,
                                                       PimEditorActivity::Mode::Title, maxLength, typingAids);
  if (!keyboard) {
    LOG_ERR("NEWS", "OOM: keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [onText = std::move(onText)](const ActivityResult& result) {
    if (result.isCancelled) {
      onText(nullptr);
      return;
    }
    const auto* typed = std::get_if<KeyboardResult>(&result.data);
    onText(typed ? &typed->text : nullptr);
  });
}

#endif  // CROSSPDA_NEWS
