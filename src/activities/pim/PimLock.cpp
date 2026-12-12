#if CROSSPDA_PIM

#include "PimLock.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <string>

#include "PimService.h"
#include "PinPadScreen.h"
#include "fontIds.h"

namespace pim_lock {

std::unique_ptr<Activity> lockScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                     std::function<void()> onUnlock) {
  PimService::setLocked(true);
  PIM_SERVICE.clearClipboard();  // nothing copied is readable past the lock
  auto screen = std::make_unique<PinPadScreen>(
      renderer, mappedInput, pim::ui::AppSlot::Today, tr(STR_PIM_PIN),
      [](const char* digits, const size_t length) { return PIM_SERVICE.checkPin(digits, length); },
      std::make_shared<bool>(false));
  screen->lockUntilPin(std::move(onUnlock));
  screen->cleanFirstDraw();  // over the sleep screen
  return screen;
}

bool hidesSleepFrame() { return PIM_SERVICE.lockArmed(); }

void drawOwnerInfo(GfxRenderer& renderer) {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::PString& owner = PIM_SERVICE.settings().typing.owner;
  if (owner.empty()) return;
  // The box's edges are on multiples of 8 on both axes, so whichever axis
  // the panel's memory runs along, a window push covers exactly the box.
  constexpr int kAlign = 8;
  constexpr int kPad = 8;
  const auto down = [](const int v) { return v / kAlign * kAlign; };
  const auto up = [](const int v) { return (v + kAlign - 1) / kAlign * kAlign; };
  int top = 0;
  int right = 0;
  int bottom = 0;
  int left = 0;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const int maxWidth = down(width - left - right) - 2 * kAlign;
  const std::string text = renderer.truncatedText(SMALL_FONT_ID, owner.c_str(), maxWidth - 2 * kPad);
  const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, text.c_str());
  const int lineHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const int boxWidth = std::min(up(textWidth + 2 * kPad), maxWidth);
  const int boxHeight = up(lineHeight + 2 * kPad);
  const int x = down((width - boxWidth) / 2);
  const int y = down(height - bottom - kAlign - boxHeight);  // bottom centre (owner, 2026-12-12)
  const auto paint = [&] {
    renderer.fillRect(x, y, boxWidth, boxHeight, false);
    renderer.drawRect(x, y, boxWidth, boxHeight, true);
    renderer.drawText(SMALL_FONT_ID, x + (boxWidth - textWidth) / 2, y + (boxHeight - lineHeight) / 2, text.c_str(),
                      true);
  };
  // A panel that keeps the grey sleep image (the Picco) paints the box over
  // it in one pass and leaves the rest of the image alone.
  paint();
  if (renderer.displayRetainedGrayscaleOverlay(x, y, boxWidth, boxHeight)) return;
  // Elsewhere a window push only drives pixels that change, so a grey pixel
  // the buffer holds as white could stay: black first, then the box, drives
  // every pixel in it.
  renderer.fillRect(x, y, boxWidth, boxHeight, true);
  renderer.displayWindow(x, y, boxWidth, boxHeight);
  paint();
  renderer.displayWindow(x, y, boxWidth, boxHeight);
}

}  // namespace pim_lock

#endif  // CROSSPDA_PIM
