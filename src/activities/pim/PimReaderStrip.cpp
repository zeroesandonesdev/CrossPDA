#include "PimReaderStrip.h"

#if CROSSPDA_PIM

#include <GfxRenderer.h>
#include <PimFrameLayout.h>
#include <PimSettings.h>

#include "PimService.h"
#include "PimStripDraw.h"
#include "PimTextRender.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;

namespace pim_reader {

int stripInset() {
  return pim::ui::readingStripShown(PIM_SERVICE.readingStrip()) ? pim::ui::kStatusStripHeight : 0;
}

uint32_t stripKey() { return pim_strip::currentKey(); }

uint32_t drawStrip(const GfxRenderer& renderer, const int inset) {
  int top = 0;
  int right = 0;
  int bottom = 0;
  int left = 0;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int width = renderer.getScreenWidth() - left - right;
  renderer.fillRect(left, top, width, inset, false);
  fui::GfxRendererTarget target = makeUiTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::Rect band{static_cast<int16_t>(left), static_cast<int16_t>(top), static_cast<int16_t>(width),
                       static_cast<int16_t>(inset)};
  return pim_strip::draw(target, device, band, PIM_SERVICE.readingStrip() & pim::ui::kStripItems, true);
}

uint32_t pushStrip(const GfxRenderer& renderer, const int inset) {
  const uint32_t key = drawStrip(renderer, inset);
  int top = 0;
  int right = 0;
  int bottom = 0;
  int left = 0;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  if (CROSSPDA_NO_DISPLAY_WINDOW) {
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  } else {
    renderer.displayWindow(left, top, renderer.getScreenWidth() - left - right, inset);
  }
  return key;
}

}  // namespace pim_reader

#endif  // CROSSPDA_PIM
