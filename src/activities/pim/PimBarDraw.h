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
// 0..count-1; `focused` (or -1) is drawn selected, for button use. Back,
// labels[0], takes the left quarter (owner, 2026-12-18); the other slots
// are equal unless a label needs more: then the others give up their spare.
void actionBar(UiAppHost::UiScreen& screen, freeink::ui::Rect bar, const char* const* labels, uint8_t count,
               freeink::ui::ActionId action, int focused);
// The app strip's slots, sized by their labels in `font` so the labels are
// equally spaced (pim::ui::appStripSlots()).
void appStripSlots(const freeink::ui::DrawTarget& target, freeink::ui::FontId font, const pim::ui::FrameRect& strip,
                   pim::ui::FrameRect* slots);
// The same for the strip at the bottom of `renderer`'s screen in the small UI font.
void appStripSlots(const GfxRenderer& renderer, pim::ui::FrameRect* slots);
// The five app slots across `strip`, tapped as `action` with value
// `firstValue` + slot.
void appStrip(UiAppHost::UiScreen& screen, freeink::ui::Rect strip, freeink::ui::ActionId action, int16_t firstValue);
// The organiser's action bar drawn straight to `renderer`, looking as
// PimScreen's, for screens that draw that way (the book's selection, spec
// pim-books): Back, labels[0] when `back`, in the left quarter; the other
// slots fitted over the rest by label width, as actionBar(). actionBarSlotAt()
// is the slot at (x, y) for the same labels, or -1.
void drawActionBar(const GfxRenderer& renderer, const pim::ui::FrameRect& bar, bool back, const char* const* labels,
                   uint8_t count);
int actionBarSlotAt(const GfxRenderer& renderer, const pim::ui::FrameRect& bar, bool back, const char* const* labels,
                    uint8_t count, int x, int y);
// The app strip at the bottom of the screen, drawn straight to `renderer`
// (CrossPoint list screens), looking as appStrip(); taps are read with
// pim::ui::appSlotAt() over appStripSlots(renderer).
void drawAppStrip(const GfxRenderer& renderer);

}  // namespace pim_bar

#endif  // CROSSPDA_PIM
