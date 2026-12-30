#pragma once

#if CROSSPDA_PIM

#include <PimList.h>

#include <atomic>

#include "PimScreen.h"

// Draws an organiser list (design D1): `count` rows from `items`, or from
// `provider` when it is set; the density's row height, light separators,
// taps (and long presses with `longPress`) sent to `action`, `height` tall
// (0: the layout area). The lists and the Project view's member tabs share it.
struct PimListRows {
  const freeink::ui::ListItem* items = nullptr;
  uint16_t count = 0;
  void (*provider)(void* context, uint16_t index, freeink::ui::ListItem& item) = nullptr;
  void* context = nullptr;
};
void drawPimList(UiAppHost::UiScreen& screen, const PimListRows& rows, freeink::ui::ActionId action, bool longPress,
                 int16_t height);

// The link mark list rows show for an item with links.
extern const freeink::ui::BitmapRef kPimLinkMark;

// A list in the content area (design D1): rows sized by the density
// setting, one page at a time (Previous and Next turn pages), and a tap on
// a row passed to onRow(). Subclasses keep the rows, built on the loop task
// and swapped in under RenderLock, and fill each visible row when drawn.
// The page is saved in the screen history, so Back returns to it.
class PimListScreen : public PimScreen {
 public:
  using PimScreen::PimScreen;

 protected:
  // The row count; read on the render task under RenderLock.
  virtual uint32_t listCount() const = 0;
  // Fills one visible row on the render task, under RenderLock. Strings
  // must stay valid until the list is drawn (keep them in the rows).
  virtual void fillRow(uint32_t index, freeink::ui::ListItem& item) const = 0;
  virtual void onRow(uint32_t index) = 0;
  // The record shown in a row; the history keeps the page's first one.
  virtual pim::RecordId rowId(uint32_t index) const = 0;
  // Shown when there are no rows.
  virtual const char* emptyText() const = 0;
  // A long press on a row, when usesLongPress() is true (loop task).
  virtual void onRowLongPress(uint32_t /*index*/) {}
  // Height kept free at the bottom of the content area for the screen's own
  // controls (the Library's view row); the list fills the rest.
  virtual int16_t reservedBottom() const { return 0; }

  // Call under RenderLock after replacing the rows: keeps the page in
  // range, and ignores row taps until the new rows are drawn. With
  // `restorePage`, shows the page the history recorded for this screen.
  void rowsChanged(bool restorePage = false);
  // False from rowsChanged() until the new rows are drawn: ignore row taps.
  bool rowsReady() const { return rowsDrawn; }
  // Shows the page holding `index`, or with `atTop` a page starting at it
  // (loop task).
  void showRow(uint32_t index, bool atTop = false);
  uint8_t rowsPerPage() const;
  // Loop task, before a page starting at `top` is shown: a list can read
  // what the page needs here, so it is drawn once.
  virtual void beforePage(uint32_t /*top*/) {}
  // The record saved in the history for a page starting at `top`.
  virtual pim::RecordId pageAnchor(uint32_t top) const { return rowId(top); }
  // Kept in the history anchor's time with the page (Contacts: its index choice).
  virtual int64_t anchorTime() const { return 0; }
  // True if pages always start at multiples of rowsPerPage() (no jumps):
  // restoring then shows the page holding the anchor.
  virtual bool alignedPages() const { return false; }

  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  bool onButtonAction(pim::ui::ButtonAction action) override;
  // Subclasses that override this call it: it marks the rows as drawn.
  void renderOverlay() override { rowsDrawn = true; }

  // The first row shown; written on the loop task under RenderLock.
  uint32_t listTop = 0;

  // A subclass drawing its own rows registers each with this action and the
  // row's index on the page as the value.
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;
  // Subclasses add their own actions from here.
  static constexpr freeink::ui::ActionId kFirstListAction = kFirstScreenAction + 1;
  static constexpr uint8_t kMaxRows = 12;  // the Small density; one tap area each

 private:
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);

  std::atomic<bool> rowsDrawn{false};
};

#endif  // CROSSPDA_PIM
