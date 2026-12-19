#include "PimBarDraw.h"

#if CROSSPDA_PIM

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>

#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;
using pim::ui::AppSlot;

namespace pim_bar {

namespace {

constexpr int16_t kActionInset = 4;
constexpr uint8_t kRuleWidth = 2;
constexpr int16_t kLabelPadding = 4;  // fui::ButtonProps::padding's sides

void ruleAbove(fui::DrawTarget& target, const fui::Rect& rect) {
  target.fill(fui::Rect{rect.x, rect.y, rect.width, kRuleWidth}, fui::Paint::solid(fui::Color::Black));
}

}  // namespace

const char* appSlotLabel(const AppSlot slot) {
  switch (slot) {
    case AppSlot::Today:
      return tr(STR_PIM_AGENDA);
    case AppSlot::Calendar:
      return tr(STR_PIM_CALENDAR);
    case AppSlot::Contacts:
      return tr(STR_PIM_CONTACTS);
    case AppSlot::Tasks:
      return tr(STR_PIM_TASKS);
    case AppSlot::Notes:
      return tr(STR_PIM_NOTES);
  }
  return "";
}

void actionBar(UiAppHost::UiScreen& screen, const fui::Rect bar, const char* const* labels, const uint8_t count,
               const fui::ActionId action, const int focused) {
  if (count == 0 || count > pim::ui::kMaxActions) return;
  ruleAbove(screen.target(), bar);
  const fui::FontId font = screen.theme().fontBody;
  fui::TextStyle style;
  style.font = font;
  // Back, labels[0], in the fixed left quarter; the rest fit over the other three.
  const int16_t backWidth = pim::ui::backQuarter(pim::ui::FrameRect{bar.x, bar.y, bar.width, bar.height}).width;
  int16_t need[pim::ui::kMaxActions];
  for (uint8_t i = 1; i < count; ++i) {
    need[i] = static_cast<int16_t>(screen.target().measureText(font, labels[i], style).width + 2 * kActionInset +
                                   2 * kLabelPadding);
  }
  int16_t widths[pim::ui::kMaxActions];
  widths[0] = backWidth;
  if (count > 1) pim::ui::fitSlots(static_cast<int16_t>(bar.width - backWidth), need + 1, count - 1, widths + 1);
  auto x = bar.x;
  for (uint8_t i = 0; i < count; ++i) {
    fui::ButtonProps button;
    button.label = labels[i];
    button.styles = fui::defaultButtonStyles();
    button.action = action;
    button.value = static_cast<int16_t>(i);
    button.state = i == focused ? fui::StateSelected : fui::StateNormal;
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.radius = 6;
    button.text.font = font;
    button.text.align = fui::TextAlign::Center;
    screen.button(button, fui::Rect{static_cast<int16_t>(x + kActionInset), static_cast<int16_t>(bar.y + kActionInset),
                                    static_cast<int16_t>(widths[i] - 2 * kActionInset),
                                    static_cast<int16_t>(bar.height - 2 * kActionInset)});
    x = static_cast<int16_t>(x + widths[i]);
  }
}

void appStrip(UiAppHost::UiScreen& screen, const fui::Rect strip, const fui::ActionId action,
              const int16_t firstValue) {
  ruleAbove(screen.target(), strip);
  fui::StyleSet slotStyles;
  slotStyles.explicitlySet = true;
  slotStyles.selected.background = fui::Paint::solid(fui::Color::Black);
  slotStyles.selected.foreground = fui::Paint::solid(fui::Color::White);
  slotStyles.active = slotStyles.selected;  // pressed
  const auto width = static_cast<int16_t>(strip.width / pim::ui::kAppSlotCount);
  for (uint8_t i = 0; i < pim::ui::kAppSlotCount; ++i) {
    const auto slot = static_cast<AppSlot>(i);
    const auto x = static_cast<int16_t>(strip.x + width * i);
    const auto slotWidth = static_cast<int16_t>(i + 1 == pim::ui::kAppSlotCount ? strip.x + strip.width - x : width);
    fui::ButtonProps button;
    button.label = appSlotLabel(slot);
    button.action = action;
    button.value = static_cast<int16_t>(firstValue + i);
    button.styles = slotStyles;
    button.borderEdges = fui::EdgesNone;
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.text.font = screen.theme().fontSmall;
    button.text.align = fui::TextAlign::Center;
    screen.button(button, fui::Rect{x, static_cast<int16_t>(strip.y + kRuleWidth), slotWidth,
                                    static_cast<int16_t>(strip.height - kRuleWidth)});
  }
}

namespace {

// The slots of drawActionBar(): Back, labels[0] when `back`, in the left
// quarter; the others fitted over the rest by label width (pim::ui::fitSlots).
uint8_t barSlots(fui::GfxRendererTarget& target, const pim::ui::FrameRect& bar, const bool back,
                 const char* const* labels, const uint8_t count, fui::Rect* slots) {
  if (count == 0 || count > pim::ui::kMaxActions) return 0;
  fui::TextStyle style;
  style.font = uiThemeTokens(target).fontBody;
  const uint8_t first = back ? 1 : 0;
  const int16_t backWidth = back ? pim::ui::backQuarter(bar).width : static_cast<int16_t>(0);
  int16_t need[pim::ui::kMaxActions] = {};
  int16_t widths[pim::ui::kMaxActions] = {};
  for (uint8_t i = first; i < count; ++i) {
    need[i] = static_cast<int16_t>(target.measureText(style.font, labels[i], style).width + 2 * kActionInset +
                                   2 * kLabelPadding);
  }
  widths[0] = backWidth;
  if (count > first) {
    pim::ui::fitSlots(static_cast<int16_t>(bar.width - backWidth), need + first, static_cast<uint8_t>(count - first),
                      widths + first);
  }
  auto x = bar.x;
  for (uint8_t i = 0; i < count; ++i) {
    slots[i] = fui::Rect{x, bar.y, widths[i], bar.height};
    x = static_cast<int16_t>(x + widths[i]);
  }
  return count;
}

}  // namespace

void drawActionBar(const GfxRenderer& renderer, const pim::ui::FrameRect& bar, const bool back,
                   const char* const* labels, const uint8_t count) {
  // As PimScreen's bar: a rule along the top, then each label as an
  // fui::Button with defaultButtonStyles() draws it (white, no border).
  fui::GfxRendererTarget target = makeUiTarget(renderer);
  const fui::Rect rect{bar.x, bar.y, bar.width, bar.height};
  target.fill(rect, fui::Paint::solid(fui::Color::White));
  ruleAbove(target, rect);
  fui::TextStyle style;
  style.font = uiThemeTokens(target).fontBody;
  style.align = fui::TextAlign::Center;
  const fui::Insets padding = fui::ButtonProps{}.padding;
  fui::Rect slots[pim::ui::kMaxActions];
  const uint8_t shown = barSlots(target, bar, back, labels, count, slots);
  for (uint8_t i = 0; i < shown; ++i) {
    const fui::Rect& slot = slots[i];
    const fui::Rect button{static_cast<int16_t>(slot.x + kActionInset), static_cast<int16_t>(slot.y + kActionInset),
                           static_cast<int16_t>(slot.width - 2 * kActionInset),
                           static_cast<int16_t>(slot.height - 2 * kActionInset)};
    target.text(button.inset(padding), labels[i], style);
  }
}

int actionBarSlotAt(const GfxRenderer& renderer, const pim::ui::FrameRect& bar, const bool back,
                    const char* const* labels, const uint8_t count, const int x, const int y) {
  fui::GfxRendererTarget target = makeUiTarget(renderer);
  fui::Rect slots[pim::ui::kMaxActions];
  const uint8_t shown = barSlots(target, bar, back, labels, count, slots);
  for (uint8_t i = 0; i < shown; ++i) {
    if (x >= slots[i].x && x < slots[i].right() && y >= slots[i].y && y < slots[i].bottom()) return i;
  }
  return -1;
}

void drawAppStrip(const GfxRenderer& renderer, const int fontId) {
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  renderer.fillRect(frame.appStrip.x, frame.appStrip.y, frame.appStrip.width, kRuleWidth);
  const int textHeight = renderer.getTextHeight(fontId);
  for (uint8_t i = 0; i < pim::ui::kAppSlotCount; ++i) {
    const auto slot = static_cast<AppSlot>(i);
    const pim::ui::FrameRect rect = pim::ui::appSlot(frame, slot);
    const char* label = appSlotLabel(slot);
    const int width = std::min(renderer.getTextWidth(fontId, label), static_cast<int>(rect.width));
    renderer.drawText(fontId, rect.x + (rect.width - width) / 2, rect.y + std::max(1, (rect.height - textHeight) / 2),
                      label);
  }
}

}  // namespace pim_bar

#endif  // CROSSPDA_PIM
