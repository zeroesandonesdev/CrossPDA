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

FrameRect actionSlot(const PimFrame& frame, uint8_t count, uint8_t index) {
  return equalSlot(frame.actionBar, count > kMaxActions ? kMaxActions : count, index);
}

FrameRect appSlot(const PimFrame& frame, AppSlot slot) {
  return equalSlot(frame.appStrip, kAppSlotCount, static_cast<uint8_t>(slot));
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

}  // namespace pim::ui
