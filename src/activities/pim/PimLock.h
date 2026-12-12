#pragma once

#if CROSSPDA_PIM

#include <functional>
#include <memory>

class Activity;
class GfxRenderer;
class MappedInputManager;

// Lock on wake and the sleep screen's owner information (spec pim-security,
// design D16). main.cpp opens the store before the first screen when
// PimService::lockMayBeDue(), then shows lockScreen() if
// PimService::lockDueAtWake(); a store opened later checks that too.
namespace pim_lock {

// The PIN pad, full screen, with no way out but the PIN (no Back, app strip,
// control centre or Home gesture), no status marks, and the owner
// information under the keys. Alarm and timer notices still show over it. `onUnlock` runs on the loop task once the PIN
// is entered; it opens the next screen. Private records stay hidden.
std::unique_ptr<Activity> lockScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                     std::function<void()> onUnlock);

// Sleep: with a lock armed, no screen is kept under the sleep screen (no
// Quick Resume frame, and transparent images go over white).
bool hidesSleepFrame();

// Draws the owner information, if set, at the bottom centre of the
// finished sleep screen, in a small box pushed to the panel on its own.
void drawOwnerInfo(GfxRenderer& renderer);

}  // namespace pim_lock

#endif  // CROSSPDA_PIM
