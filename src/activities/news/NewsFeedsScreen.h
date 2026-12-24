#pragma once

#if CROSSPDA_NEWS

#include <functional>
#include <memory>
#include <string>

#include "NewsListScreen.h"

// News (spec news-reading "News app", news-feeds "Feed list"): All
// articles, then each feed with its unread count; a tap opens its articles.
// Refresh fetches every feed; New adds a feed or imports an OPML file. A
// long press on a feed edits or removes it; on any row it also sets how
// many articles each feed keeps (one setting for all feeds, as in
// feeds.json), Refresh at sleep, and imports OPML.
class NewsFeedsScreen final : public NewsListScreen {
 public:
  NewsFeedsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  uint8_t actionCount() const override { return 2; }
  const char* actionLabel(uint8_t index) const override;
  void onAction(uint8_t index) override;
  bool usesLongPress() const override { return true; }

  uint32_t listCount() const override;
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  void onRowLongPress(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override;
  const char* emptyText() const override;
  void reload() override;

 private:
  // A feed being added or edited, kept across the editor's keyboards.
  struct Draft {
    news_shelf::FeedFields fields;
    bool adding = true;
    size_t place = 0;  // editing: the feed's place in feeds.json
    news::Str url;     // and its URL as listed
  };

  void chooseNew();
  void addFeed();
  void editFeed(size_t place);
  // The editor: Name, Address, User, Password, Full text, Save; Back drops it.
  void showEditor(std::shared_ptr<Draft> draft);
  void saveDraft(const std::shared_ptr<Draft>& draft);
  void typePassword(std::function<void(const std::string*)> onText, const std::string& start);
  void removeFeed(size_t place);
  void chooseKeep();
  // Refresh at sleep: Off, or every 1 to 24 hours (app.json).
  void chooseSleepRefresh();
  void importOpml();

  // Read by the render task under RenderLock.
  news_shelf::FeedList list;
  pim::PVector<pim::PString> unreadText;  // per row: "3 unread", or empty
};

#endif  // CROSSPDA_NEWS
