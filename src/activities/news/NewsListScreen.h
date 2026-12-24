#pragma once

#if CROSSPDA_NEWS

#include <functional>
#include <string>

#include "NewsShelf.h"
#include "activities/pim/PimListScreen.h"

// What the News screens share (openspec news-reader D4): the refresh line
// under the list (progress, the last run's outcome or why it didn't start;
// news_status), the Refresh action that turns into Cancel while a refresh
// runs, and the rows read again when it ends. The refresh goes on when the
// screen is left (say, to read an article); sleep stops it.
class NewsListScreen : public PimListScreen {
 public:
  using PimListScreen::PimListScreen;

  void loop() override;

 protected:
  bool filtersByNotebook() const override { return false; }
  int16_t reservedBottom() const override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;

  // Loop task: reads the files and swaps the rows in under RenderLock.
  virtual void reload() = 0;

  // The Refresh action: Cancel while a refresh runs.
  const char* refreshLabel() const;
  void onRefresh();
  // A change's outcome: the rows read again, or a message saying why not.
  void afterChange(news_shelf::Status status);
  // A choice popup with a wrapped line under its title. Loop task.
  void showChoices(const char* title, const char* headline, const char* const* labels, int count, int current,
                   std::function<void(int)> onSelect);
  // The organiser keyboard; `onText` gets the text, or null if cancelled.
  void typeText(const char* header, const std::string& start, size_t maxLength, bool typingAids,
                std::function<void(const std::string*)> onText);

 private:
  // Loop task: the refresh line read again.
  void updateStatus();

  pim::PString status;  // under RenderLock; empty: no line
  bool wasRunning = false;
  uint16_t shownFeed = 0;
  uint16_t shownFeeds = 0;
};

#endif  // CROSSPDA_NEWS
