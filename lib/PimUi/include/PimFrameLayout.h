#pragma once

// The fixed frame of every organiser screen (spec pim-appearance, design D1):
// status strip, title row, content, action bar and app strip, top to bottom.
#include <cstdint>

namespace pim::ui {

constexpr int16_t kStatusStripHeight = 32;
constexpr int16_t kTitleRowHeight = 56;
constexpr int16_t kActionBarHeight = 64;
constexpr int16_t kAppStripHeight = 64;
constexpr uint8_t kMaxActions = 4;
constexpr int16_t kMinTouchSize = 48;

// The app strip's slots, left to right (spec pim-navigation).
enum class AppSlot : uint8_t { Today, Calendar, Contacts, Tasks, Notes };
constexpr uint8_t kAppSlotCount = 5;

struct FrameRect {
  int16_t x = 0;
  int16_t y = 0;
  int16_t width = 0;
  int16_t height = 0;
};

struct PimFrame {
  FrameRect status;
  FrameRect title;
  FrameRect content;  // whatever height is left: 584 px on an 800 px portrait screen
  FrameRect actionBar;
  FrameRect appStrip;
};

PimFrame pimFrame(int16_t width, int16_t height);
// The action bar's slots: Back first when `back`, then up to the rest of
// kMaxActions of the screen's `actionCount` actions. `firstAction` is the
// slot of action 0; `overflow` is set when some actions don't fit.
struct ActionBarLayout {
  uint8_t slots = 0;
  uint8_t firstAction = 0;
  uint8_t actions = 0;
  bool overflow = false;
};
ActionBarLayout actionBarLayout(bool back, uint8_t actionCount);
// Slot `index` of `layout` across the action bar (owner, 2026-12-18): Back
// always takes the left quarter, alone or not, and the actions share the
// other three quarters equally. Without Back the actions share the bar.
FrameRect actionBarSlot(const PimFrame& frame, const ActionBarLayout& layout, uint8_t index);
FrameRect actionBarSlot(const FrameRect& bar, const ActionBarLayout& layout, uint8_t index);
// The left quarter of `bar`, where Back goes.
FrameRect backQuarter(const FrameRect& bar);
// The app strip's slots for labels `textWidths` px wide (owner, 2026-12-19):
// each slot is its label plus the same padding on both sides, so the gaps
// between labels are equal and each label is centred in its slot. Equal
// slots when the labels don't fit or a slot would be under kMinTouchSize.
void appStripSlots(const FrameRect& strip, const int16_t* textWidths, FrameRect* slots);
// Widths for `count` slots across `total`: equal, unless a slot `need`s
// more; the others then give up what they don't need, the widest first. A
// need that can't be met gets what is left. The widths add up to `total`.
void fitSlots(int16_t total, const int16_t* need, uint8_t count, int16_t* widths);
// The slot of appStripSlots() at (x, y), or -1 outside the strip.
int appSlotAt(const FrameRect* slots, int16_t x, int16_t y);

// CrossPoint list screens opened from organiser Settings (design D40) get a
// Back row in place of the header "<", on portrait touch boards only.
bool organiserLookApplies(bool requested, bool touch, bool portrait);
// The Back row: the bottom kMinTouchSize px of `area`. It does not use the
// theme's button-hint band, which is 0 px on touch boards.
FrameRect backRow(const FrameRect& area);

}  // namespace pim::ui
