#include "PimBarDraw.h"

#if CROSSPDA_PIM

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>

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
  int16_t need[pim::ui::kMaxActions];
  for (uint8_t i = 0; i < count; ++i) {
    need[i] = static_cast<int16_t>(screen.target().measureText(font, labels[i], style).width + 2 * kActionInset +
                                   2 * kLabelPadding);
  }
  int16_t widths[pim::ui::kMaxActions];
  pim::ui::fitSlots(bar.width, need, count, widths);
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
