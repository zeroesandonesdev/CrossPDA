#pragma once

// The organiser's action bar and app strip, for screens outside PimScreen:
// the reading bar and CrossPoint's Font screen (spec pim-books "Reading
// bar", design D40). Same look as PimScreen::buildFrame().
#if CROSSPDA_PIM

#include <PimFrameLayout.h>

#include "components/UiAppHost.h"

class GfxRenderer;

namespace pim_bar {

const char* appSlotLabel(pim::ui::AppSlot slot);

// `count` labelled buttons across `bar`, tapped as `action` with values
// 0..count-1; `focused` (or -1) is drawn selected, for button use. Slots
// are equal unless a label needs more: then the others give up their spare.
void actionBar(UiAppHost::UiScreen& screen, freeink::ui::Rect bar, const char* const* labels, uint8_t count,
               freeink::ui::ActionId action, int focused);
// The five app slots across `strip`, tapped as `action` with value
// `firstValue` + slot.
void appStrip(UiAppHost::UiScreen& screen, freeink::ui::Rect strip, freeink::ui::ActionId action, int16_t firstValue);
// The app strip at the bottom of the screen, drawn straight to `renderer`
// (CrossPoint list screens); taps are read with pim::ui::appSlotAt().
void drawAppStrip(const GfxRenderer& renderer, int fontId);

}  // namespace pim_bar

#endif  // CROSSPDA_PIM
