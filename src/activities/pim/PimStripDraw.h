#pragma once

// The status strip's drawing, shared by organiser screens and the reader's
// strip (spec pim-appearance, design D8).
#if CROSSPDA_PIM

#include <FreeInkUICore.h>

#include <cstddef>
#include <cstdint>

namespace pim_strip {

// Date on the left, time centred, battery on the right with the marks that
// apply to its left, always left to right. `items` are pim::ui::kStrip* bits.
// `reader`: the reader's strip, where Hide battery % "In reader" applies.
// Returns the redraw key of what it drew (pim::ui::statusStripKey).
uint32_t draw(freeink::ui::DrawTarget& target, const freeink::ui::DeviceContext& device, freeink::ui::Rect strip,
              uint8_t items, bool reader);
// The key the strip would have now.
uint32_t currentKey();
// "Sat 12 Dec 14:33" from CrossPoint's header clock text `time`, for its own
// screens' headers (design D8), both from halClock. False when it isn't set.
bool dateAndTime(char* out, size_t size, const char* time);

}  // namespace pim_strip

#endif  // CROSSPDA_PIM
