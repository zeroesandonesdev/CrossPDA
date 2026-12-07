#include "PimScreen.h"

#if CROSSPDA_PIM

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <utility>

namespace fui = freeink::ui;
using pim::ui::AppSlot;

namespace {

// One handler for the whole frame, so subclasses keep five of the six.
constexpr fui::ActionId kActionFrame = 1;
constexpr int16_t kValueNotebook = 0;
constexpr int16_t kValueFirstAction = 10;
constexpr int16_t kValueFirstAppSlot = 20;

constexpr int16_t kTitleTabTop = 8;
constexpr int16_t kTitleTabPadding = 16;
constexpr int16_t kNotebookWidth = 160;
constexpr int16_t kActionInset = 4;
constexpr uint8_t kRuleWidth = 2;

fui::Rect toRect(const pim::ui::FrameRect& r) { return fui::Rect{r.x, r.y, r.width, r.height}; }

const char* appSlotLabel(AppSlot slot) {
  switch (slot) {
    case AppSlot::Home:
      return tr(STR_HOME_SHORTCUT);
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

// A ruled line across the top edge of `rect`.
void ruleAbove(fui::DrawTarget& target, const fui::Rect& rect) {
  target.fill(fui::Rect{rect.x, rect.y, rect.width, kRuleWidth}, fui::Paint::solid(fui::Color::Black));
}

}  // namespace

PimScreen::PimScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput, AppSlot app)
    : Activity(std::move(name), renderer, mappedInput), UiAppHost(renderer), currentApp(app) {}

void PimScreen::onEnter() {
  Activity::onEnter();
  resetUi();
  app.on(kActionFrame, &PimScreen::onFrameEvent, this);
  onEnterScreen();
  app.setScreen(&PimScreen::frameScreen, this);
  requestUpdate();
}

void PimScreen::loop() {
  const auto route = routeTouch(mappedInput);
  if (route.routed && app.invalidated()) requestUpdate();
  if (route) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) finish();
}

void PimScreen::render(RenderLock&&) {
  renderer.clearScreen();
  renderUi();
  if (app.interactionOverflowed() || app.handlerOverflowed()) {
    LOG_ERR("PIM", "%s: too many tap areas or handlers; some taps are dropped", name.c_str());
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void PimScreen::onAppSlot(AppSlot slot) {
  if (slot == AppSlot::Home) {
    onGoHome();
    return;
  }
  LOG_INF("PIM", "App slot %u has no app yet", static_cast<unsigned>(slot));
}

void PimScreen::frameScreen(UiScreen& screen, void* user) { static_cast<PimScreen*>(user)->buildFrame(screen); }

void PimScreen::buildFrame(UiScreen& screen) {
  const fui::Rect full = screen.device().screen();
  const pim::ui::PimFrame frame = pim::ui::pimFrame(full.width, full.height);
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();

  // Status strip: drawn by task 1.8; for now only its rule.
  ruleAbove(target, toRect(frame.title));

  // Title row: a black tab with the screen title on the left, the notebook on the right.
  fui::TextStyle titleText;
  titleText.font = theme.fontTitle;
  titleText.bold = true;
  titleText.color = fui::Color::White;
  titleText.align = fui::TextAlign::Center;
  const char* titleLabel = title();
  const int16_t tabWidth =
      static_cast<int16_t>(target.measureText(titleText.font, titleLabel, titleText).width + 2 * kTitleTabPadding);
  const fui::Rect tab{0, static_cast<int16_t>(frame.title.y + kTitleTabTop),
                      std::min<int16_t>(tabWidth, static_cast<int16_t>(full.width - kNotebookWidth)),
                      static_cast<int16_t>(frame.title.height - kTitleTabTop)};
  target.fill(tab, fui::Paint::solid(fui::Color::Black), 8, fui::CornerTopRight);
  target.text(fui::Rect{static_cast<int16_t>(tab.x + kTitleTabPadding), tab.y,
                        static_cast<int16_t>(tab.width - 2 * kTitleTabPadding), tab.height},
              titleLabel, titleText);

  fui::ButtonProps notebook;
  notebook.label = tr(STR_PIM_ALL);
  notebook.action = kActionFrame;
  notebook.value = kValueNotebook;
  notebook.minTouchSize = pim::ui::kMinTouchSize;
  notebook.borderEdges = fui::EdgesNone;
  notebook.text.font = theme.fontBody;
  screen.button(notebook, fui::Rect{static_cast<int16_t>(full.width - kNotebookWidth),
                                    static_cast<int16_t>(frame.title.y + kRuleWidth), kNotebookWidth,
                                    static_cast<int16_t>(frame.title.height - kRuleWidth)});

  // Action bar: up to four equal buttons.
  ruleAbove(target, toRect(frame.actionBar));
  const uint8_t actions = std::min<uint8_t>(actionCount(), pim::ui::kMaxActions);
  for (uint8_t i = 0; i < actions; ++i) {
    fui::ButtonProps button;
    button.label = actionLabel(i);
    button.action = kActionFrame;
    button.value = static_cast<int16_t>(kValueFirstAction + i);
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.radius = 6;
    button.text.font = theme.fontBody;
    button.text.align = fui::TextAlign::Center;
    const fui::Rect slot = toRect(pim::ui::actionSlot(frame, actions, i));
    screen.button(button,
                  fui::Rect{static_cast<int16_t>(slot.x + kActionInset), static_cast<int16_t>(slot.y + kActionInset),
                            static_cast<int16_t>(slot.width - 2 * kActionInset),
                            static_cast<int16_t>(slot.height - 2 * kActionInset)});
  }

  // App strip: the current app is shown inverted.
  ruleAbove(target, toRect(frame.appStrip));
  fui::StyleSet slotStyles;
  slotStyles.explicitlySet = true;
  slotStyles.selected.background = fui::Paint::solid(fui::Color::Black);
  slotStyles.selected.foreground = fui::Paint::solid(fui::Color::White);
  slotStyles.active = slotStyles.selected;  // pressed
  for (uint8_t i = 0; i < pim::ui::kAppSlotCount; ++i) {
    const auto slot = static_cast<AppSlot>(i);
    fui::ButtonProps button;
    button.label = appSlotLabel(slot);
    button.action = kActionFrame;
    button.value = static_cast<int16_t>(kValueFirstAppSlot + i);
    button.state = slot == currentApp ? fui::StateSelected : fui::StateNormal;
    button.styles = slotStyles;
    button.borderEdges = fui::EdgesNone;
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.text.font = theme.fontSmall;  // 96 px slots: longer translations end in "..."
    button.text.align = fui::TextAlign::Center;
    const fui::Rect rect = toRect(pim::ui::appSlot(frame, slot));
    screen.button(button, fui::Rect{rect.x, static_cast<int16_t>(rect.y + kRuleWidth), rect.width,
                                    static_cast<int16_t>(rect.height - kRuleWidth)});
  }

  // Content last, so the frame's taps are registered even if the content
  // fills the interaction table. The layout area is narrowed too, so SDK
  // lists and centred text stay inside the content band.
  const fui::Rect content = toRect(frame.content);
  screen.setContentMarginFromScreen(
      fui::Insets{content.y, 0, static_cast<int16_t>(full.height - content.y - content.height), 0});
  buildContent(screen, content);
  ruleAbove(target, content);  // after the content, so a filled first row can't cover it
}

void PimScreen::onFrameEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<PimScreen*>(user);
  const int16_t value = event.value;
  if (value == kValueNotebook) {
    self->onNotebookPicker();
  } else if (value >= kValueFirstAppSlot && value < kValueFirstAppSlot + pim::ui::kAppSlotCount) {
    self->app.clearTapFlash();  // the tap leaves this screen
    self->onAppSlot(static_cast<AppSlot>(value - kValueFirstAppSlot));
  } else if (value >= kValueFirstAction && value < kValueFirstAction + pim::ui::kMaxActions &&
             value - kValueFirstAction < self->actionCount()) {
    self->onAction(static_cast<uint8_t>(value - kValueFirstAction));
  }
}

#endif  // CROSSPDA_PIM
