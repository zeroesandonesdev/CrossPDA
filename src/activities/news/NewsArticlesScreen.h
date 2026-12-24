#pragma once

#if CROSSPDA_NEWS

#include <PimDateFormat.h>

#include <string_view>

#include "NewsListScreen.h"

// A feed's articles, or every feed's (spec news-reading): newest first,
// each with its date (and its feed in All), unread ones marked. A tap opens
// the article in the reader and marks it read; leaving the reader comes
// back here. A long press offers Mark read or unread, Keep (never removed
// by keeping) and Delete. Refresh fetches every feed.
class NewsArticlesScreen final : public NewsListScreen {
 public:
  // `anchor`: feedAnchor(), as kept in the screen history.
  NewsArticlesScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, int64_t anchor);

  // A feed's folder, or empty for All, as a history anchor: a hash, so a
  // feed added or removed meanwhile doesn't change which one comes back.
  static int64_t feedAnchor(std::string_view folder);

 protected:
  const char* title() const override;
  uint8_t actionCount() const override { return 1; }
  const char* actionLabel(uint8_t /*index*/) const override { return refreshLabel(); }
  void onAction(uint8_t /*index*/) override { onRefresh(); }
  bool usesLongPress() const override { return true; }

  uint32_t listCount() const override { return static_cast<uint32_t>(rows.size()); }
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  void onRowLongPress(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override { return rows[index].id; }
  int64_t anchorTime() const override { return anchor; }
  const char* emptyText() const override;
  void reload() override;

 private:
  struct Row {
    news::ArticleRow article;
    pim::RecordId id{};   // from the feed and key, to restore the page
    pim::PString label;   // the title, after a dot when unread
    char value[64] = "";  // "Kept · BBC · 8 Dec"
  };

  // Where the article is, for the shelf's changes.
  news_shelf::ArticleRef refOf(const Row& row) const;
  void deleteArticle(const news_shelf::ArticleRef& ref, const pim::PString& title);

  int64_t anchor;  // feedAnchor() of the feed shown, 0: All
  int feed = -1;   // its place in `feeds`, -1: All
  // Read by the render task under RenderLock.
  news::Vec<news_shelf::Feed> feeds;
  pim::PVector<Row> rows;
  pim::PString titleText;
  news::Load load = news::Load::Ok;
};

#endif  // CROSSPDA_NEWS
