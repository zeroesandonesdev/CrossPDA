#include "PimDatePicker.h"

#include <PimRecurrence.h>

#include <algorithm>

namespace pim::ui {

namespace {

constexpr int16_t kGap = 6;          // between boxes
constexpr int16_t kSectionGap = 14;  // between the years, months and days
constexpr int kRows = 1 + 12 / kPickerMonthColumns + kPickerDayRows;

// Box `index` of `columns` equal ones across `area`, on the row at `y`.
FrameRect cell(const FrameRect area, const int columns, const int index, const int16_t y, const int16_t height) {
  const int width = area.width - (columns - 1) * kGap;
  const int left = area.x + index * width / columns + index * kGap;
  const int right = area.x + (index + 1) * width / columns + index * kGap;
  return FrameRect{static_cast<int16_t>(left), y, static_cast<int16_t>(right - left), height};
}

bool inside(const FrameRect& r, const int16_t x, const int16_t y) {
  return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

}  // namespace

bool layoutDatePicker(const FrameRect area, DatePickerLayout& out) {
  const int spare = area.height - 2 * kSectionGap - (kRows - 3) * kGap;
  const int rowHeight = std::min(spare / kRows, 72);  // no taller than a finger needs
  const int dayWidth = (area.width - (kPickerDayColumns - 1) * kGap) / kPickerDayColumns;
  if (rowHeight < kMinTouchSize || dayWidth < kMinTouchSize) return false;
  const auto height = static_cast<int16_t>(rowHeight);
  auto y = area.y;
  for (int i = 0; i < kPickerYears; ++i) out.years[i] = cell(area, kPickerYears, i, y, height);
  y = static_cast<int16_t>(y + height + kSectionGap);
  for (int i = 0; i < 12; ++i) {
    const int row = i / kPickerMonthColumns;
    out.months[i] = cell(area, kPickerMonthColumns, i % kPickerMonthColumns,
                         static_cast<int16_t>(y + row * (height + kGap)), height);
  }
  y = static_cast<int16_t>(y + 2 * height + kGap + kSectionGap);
  for (int i = 0; i < 31; ++i) {
    const int row = i / kPickerDayColumns;
    out.days[i] =
        cell(area, kPickerDayColumns, i % kPickerDayColumns, static_cast<int16_t>(y + row * (height + kGap)), height);
  }
  return true;
}

PickerHit datePickerHit(const DatePickerLayout& layout, const int dayCount, const int16_t x, const int16_t y) {
  PickerHit hit;
  for (int i = 0; i < kPickerYears; ++i) {
    if (inside(layout.years[i], x, y)) return PickerHit{PickerHit::Kind::Year, i};
  }
  for (int i = 0; i < 12; ++i) {
    if (inside(layout.months[i], x, y)) return PickerHit{PickerHit::Kind::Month, i + 1};
  }
  for (int i = 0; i < std::min(dayCount, 31); ++i) {
    if (inside(layout.days[i], x, y)) return PickerHit{PickerHit::Kind::Day, i + 1};
  }
  return hit;
}

int clampDay(const int year, const int month, const int day) { return std::clamp(day, 1, daysInMonth(year, month)); }

}  // namespace pim::ui
