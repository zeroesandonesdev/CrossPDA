#pragma once

// The organiser screens' status strip (spec pim-appearance, design D8).
#if CROSSPDA_PIM

#include <FreeInkUICore.h>

#include <cstddef>
#include <cstdint>

namespace pim_strip {

// Date on the left, time centred, battery on the right with the marks that
// apply to its left, always left to right. `items` are pim::ui::kStrip* bits.
// Returns the redraw key of what it drew (pim::ui::statusStripKey).
uint32_t draw(freeink::ui::DrawTarget& target, const freeink::ui::DeviceContext& device, freeink::ui::Rect strip,
              uint8_t items);
// The key the strip would have now.
uint32_t currentKey();
// Any task: the shown organiser screen redraws its strip only (as its own
// strip tick), e.g. for the big-step note of a background sync.
void requestTick();
// Render task: true once after requestTick().
bool takeTick();
// "Sat 12 Dec 14:33" from CrossPoint's header clock text `time`, for its own
// screens' headers (design D8), both from halClock. False when it isn't set.
bool dateAndTime(char* out, size_t size, const char* time);

}  // namespace pim_strip

#endif  // CROSSPDA_PIM
