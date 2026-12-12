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
// Slot `index` of `count` equal slots across the action bar; count is capped
// at kMaxActions. The last slot takes any leftover pixels.
FrameRect actionSlot(const PimFrame& frame, uint8_t count, uint8_t index);
FrameRect appSlot(const PimFrame& frame, AppSlot slot);

}  // namespace pim::ui
