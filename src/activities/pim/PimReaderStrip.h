#pragma once

// The status strip while reading (spec pim-appearance "Status strip while
// reading", design D8): kept above the page's text, never over it.
#if CROSSPDA_PIM

#include <cstdint>

class GfxRenderer;

namespace pim_reader {

// Height kept at the top of reader pages for the strip; 0 when it is off.
// Loop task: the reader keeps the value its pages were laid out with.
int stripInset();
// The strip's redraw key: it changes with the minute and the marks.
uint32_t stripKey();
// Draws the strip across the top `inset` pixels of the viewable area and
// returns its redraw key. Render task, or the loop task holding RenderLock.
uint32_t drawStrip(const GfxRenderer& renderer, int inset);
// Draws the strip and pushes only its band with a window refresh. Only for a
// plain black and white page: the caller holds RenderLock.
uint32_t pushStrip(const GfxRenderer& renderer, int inset);

}  // namespace pim_reader

#endif  // CROSSPDA_PIM
