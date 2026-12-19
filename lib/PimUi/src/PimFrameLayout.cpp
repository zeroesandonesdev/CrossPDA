#include "PimFrameLayout.h"

namespace pim::ui {

namespace {

FrameRect equalSlot(const FrameRect& bar, uint8_t count, uint8_t index) {
  if (count == 0 || index >= count) return {};
  const int16_t width = static_cast<int16_t>(bar.width / count);
  const int16_t x = static_cast<int16_t>(bar.x + width * index);
  const int16_t last = static_cast<int16_t>(bar.x + bar.width - x);
  return {x, bar.y, index + 1 == count ? last : width, bar.height};
}

}  // namespace

PimFrame pimFrame(int16_t width, int16_t height) {
  PimFrame frame;
  frame.status = {0, 0, width, kStatusStripHeight};
  frame.title = {0, kStatusStripHeight, width, kTitleRowHeight};
  frame.appStrip = {0, static_cast<int16_t>(height - kAppStripHeight), width, kAppStripHeight};
  frame.actionBar = {0, static_cast<int16_t>(frame.appStrip.y - kActionBarHeight), width, kActionBarHeight};
  const int16_t contentTop = kStatusStripHeight + kTitleRowHeight;
  const int16_t contentHeight = static_cast<int16_t>(frame.actionBar.y - contentTop);
  frame.content = {0, contentTop, width, contentHeight > 0 ? contentHeight : static_cast<int16_t>(0)};
  return frame;
}

void appStripSlots(const FrameRect& strip, const int16_t* textWidths, FrameRect* slots) {
  int text = 0;
  for (uint8_t i = 0; i < kAppSlotCount; ++i) text += textWidths[i] > 0 ? textWidths[i] : 0;
  const int spare = strip.width - text;
  const int extra = spare > 0 ? spare / kAppSlotCount : 0;
  bool fits = spare >= 0;
  for (uint8_t i = 0; fits && i < kAppSlotCount; ++i) fits = textWidths[i] + extra >= kMinTouchSize;
  if (!fits) {
    for (uint8_t i = 0; i < kAppSlotCount; ++i) slots[i] = equalSlot(strip, kAppSlotCount, i);
    return;
  }
  int left = spare - extra * kAppSlotCount;  // leftover pixels, one each from the first slot
  int16_t x = strip.x;
  for (uint8_t i = 0; i < kAppSlotCount; ++i) {
    int width = (textWidths[i] > 0 ? textWidths[i] : 0) + extra;
    if (left > 0) {
      ++width;
      --left;
    }
    if (i + 1 == kAppSlotCount) width = strip.x + strip.width - x;
    slots[i] = {x, strip.y, static_cast<int16_t>(width), strip.height};
    x = static_cast<int16_t>(x + width);
  }
}

void fitSlots(const int16_t total, const int16_t* need, const uint8_t count, int16_t* widths) {
  if (count == 0) return;
  const auto equal = static_cast<int16_t>(total / count);
  int missing = 0;  // what the slots that need more are missing
  for (uint8_t i = 0; i < count; ++i) {
    widths[i] = equal;
    if (need[i] > equal) missing += need[i] - equal;
  }
  widths[count - 1] = static_cast<int16_t>(total - equal * (count - 1));  // leftover pixels
  // Take one pixel at a time from the slot with the most spare.
  while (missing > 0) {
    int giver = -1;
    int spare = 0;
    for (uint8_t i = 0; i < count; ++i) {
      if (widths[i] - need[i] > spare) {
        spare = widths[i] - need[i];
        giver = i;
      }
    }
    int taker = -1;
    for (uint8_t i = 0; i < count && taker < 0; ++i) {
      if (need[i] > widths[i]) taker = i;
    }
    if (giver < 0 || taker < 0) break;
    --widths[giver];
    ++widths[taker];
    --missing;
  }
}

int appSlotAt(const FrameRect* slots, const int16_t x, const int16_t y) {
  for (uint8_t i = 0; i < kAppSlotCount; ++i) {
    const FrameRect& slot = slots[i];
    if (x >= slot.x && x < slot.x + slot.width && y >= slot.y && y < slot.y + slot.height) return i;
  }
  return -1;
}

bool organiserLookApplies(const bool requested, const bool touch, const bool portrait) {
  return requested && touch && portrait;
}

FrameRect backRow(const FrameRect& area) {
  const int16_t height = area.height < kMinTouchSize ? area.height : kMinTouchSize;
  return FrameRect{area.x, static_cast<int16_t>(area.y + area.height - height), area.width, height};
}

ActionBarLayout actionBarLayout(const bool back, const uint8_t actionCount) {
  ActionBarLayout layout;
  layout.firstAction = back ? 1 : 0;
  const uint8_t room = static_cast<uint8_t>(kMaxActions - layout.firstAction);
  layout.actions = actionCount < room ? actionCount : room;
  layout.overflow = actionCount > room;
  layout.slots = static_cast<uint8_t>(layout.firstAction + layout.actions);
  return layout;
}

FrameRect backQuarter(const FrameRect& bar) {
  return FrameRect{bar.x, bar.y, static_cast<int16_t>(bar.width / kMaxActions), bar.height};
}

FrameRect actionBarSlot(const FrameRect& bar, const ActionBarLayout& layout, const uint8_t index) {
  if (index >= layout.slots) return {};
  if (layout.firstAction == 0) return equalSlot(bar, layout.slots, index);
  const FrameRect back = backQuarter(bar);
  if (index == 0) return back;
  const FrameRect rest{static_cast<int16_t>(back.x + back.width), back.y, static_cast<int16_t>(bar.width - back.width),
                       back.height};
  return equalSlot(rest, layout.actions, static_cast<uint8_t>(index - 1));
}

FrameRect actionBarSlot(const PimFrame& frame, const ActionBarLayout& layout, const uint8_t index) {
  return actionBarSlot(frame.actionBar, layout, index);
}

}  // namespace pim::ui
