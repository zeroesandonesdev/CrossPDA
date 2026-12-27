#include "PimStripDraw.h"

#if CROSSPDA_PIM

#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>
#include <FreeInkUIIcon.h>
#include <HalClock.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <I18n.h>
#include <PimDateFormat.h>
#include <PimSettings.h>
#include <PimStatusStrip.h>

#include <algorithm>
#include <atomic>
#include <cstdio>

#include "CrossPointSettings.h"
#include "PimService.h"
#include "PimStatusIcons.h"
#include "PimSyncJob.h"
#include "PimWeatherFetch.h"
#include "activities/ActivityManager.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kStripPadding = 8;
constexpr int16_t kStripGap = 8;
constexpr int16_t kMarkSize = 20;
constexpr int16_t kBatteryGlyphWidth = 16;
constexpr int16_t kBatteryNubWidth = 2;  // batteryIndicator's terminal

// In pim::ui::StatusMark order.
const freeink::Icon* const kMarkIcons[] = {&icon_pim_alarm_20, &icon_pim_sync_20, &icon_pim_sync_failed_20,
                                           &icon_pim_offline_20, &icon_pim_private_20};
static_assert(sizeof(kMarkIcons) / sizeof(kMarkIcons[0]) == pim::ui::kStatusMarkCount, "one icon per status mark");

}  // namespace

namespace pim_strip {

namespace {
// In the redraw key while a background sync writes a big batch, so the
// strip is drawn again once it ends.
constexpr uint32_t kBigStepKey = 0x80000000u;
}  // namespace

uint32_t draw(fui::DrawTarget& target, const fui::DeviceContext& device, const fui::Rect strip, const uint8_t items) {
  const fui::Rect inner = strip.inset(fui::Insets{0, kStripPadding, 0, kStripPadding});

  uint32_t date = 0;
  uint32_t seconds = 0;
  const bool clockSet = PIM_SERVICE.localNow(date, seconds);
  const uint8_t marks = PIM_SERVICE.statusMarks();
  const bool bigStep = pim_sync_job::bigStepRunning();
  const uint32_t key =
      (clockSet ? pim::ui::statusStripKey(date, seconds, marks) : pim::ui::statusStripKey(0, 0, marks)) ^
      (bigStep ? kBigStepKey : 0);

  fui::TextStyle text;
  text.font = fui::GfxRendererTarget::FONT_LABEL;  // as CrossPoint's header status
  int16_t timeRight = inner.x;
  if (clockSet && (items & pim::ui::kStripDate)) {
    // English day and month names (owner decision).
    char dateText[pim::ui::kDateTextSize];
    pim::ui::formatDate(dateText, sizeof(dateText), date, pim::ui::DateStyle::Short,
                        PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames);
    text.align = fui::TextAlign::Left;
    target.text(inner, dateText, text);
  }
  if (bigStep) {  // about a second: the screen may not answer meanwhile
    const char* note = tr(STR_PIM_SYNC_BIG_ITEM);
    text.align = fui::TextAlign::Center;
    target.text(strip, note, text);
    timeRight = static_cast<int16_t>(strip.x + (strip.width + target.measureText(text.font, note, text).width) / 2);
  } else if (clockSet && (items & pim::ui::kStripTime)) {
    // 12/24-hour follows SETTINGS.clockFormat.
    char timeText[pim::ui::kDateTextSize];
    pim::ui::formatTime(timeText, sizeof(timeText), static_cast<uint16_t>(seconds / 60), SETTINGS.clockFormat != 1,
                        pim::ui::kEnglishDateNames);
    text.align = fui::TextAlign::Center;
    target.text(strip, timeText, text);
    const int16_t timeWidth = target.measureText(text.font, timeText, text).width;
    timeRight = static_cast<int16_t>(strip.x + (strip.width + timeWidth) / 2);
  }

  int16_t marksRight = inner.right();
  if (items & pim::ui::kStripBattery) {
    fui::BatteryIndicatorProps battery;
    const uint16_t percent = powerManager.getBatteryPercentage();
    battery.percent = static_cast<uint8_t>(std::min<uint16_t>(percent, 100));
    battery.charging = gpio.isUsbConnected();
    char percentText[8];
    int16_t batteryWidth = static_cast<int16_t>(kBatteryGlyphWidth + kBatteryNubWidth);
    text.align = fui::TextAlign::Left;
    if (SETTINGS.hideBatteryPercentage != CrossPointSettings::HIDE_ALWAYS) {
      snprintf(percentText, sizeof(percentText), "%u%%", static_cast<unsigned>(battery.percent));
      battery.label = percentText;
      batteryWidth =
          static_cast<int16_t>(batteryWidth + battery.gap + target.measureText(text.font, percentText, text).width);
    }
    battery.text = text;
    battery.glyphWidth = kBatteryGlyphWidth;
    battery.glyphHeight = 12;
    marksRight = static_cast<int16_t>(inner.right() - batteryWidth);
    // batteryIndicator draws through a frame; this one takes no taps.
    fui::InteractionBuffer<1> interactions;
    const fui::InputSnapshot noInput{};
    fui::Frame<1> frame(target, device, noInput, interactions);
    fui::batteryIndicator(frame, fui::Rect{marksRight, inner.y, batteryWidth, inner.height}, battery);
    marksRight = static_cast<int16_t>(marksRight - kStripGap);
  }

  if (!(items & pim::ui::kStripMarks)) return key;
  int16_t x = marksRight;  // the next mark's right edge
  for (uint8_t i = pim::ui::kStatusMarkCount; i-- > 0;) {
    if (!(marks & pim::ui::markBit(static_cast<pim::ui::StatusMark>(i)))) continue;
    x = static_cast<int16_t>(x - kMarkSize);
    if (x < timeRight + kStripGap) break;  // never over the time
    const fui::Rect icon{x, static_cast<int16_t>(inner.y + (inner.height - kMarkSize) / 2), kMarkSize, kMarkSize};
    target.bitmap(icon, fui::bitmapFromIcon(*kMarkIcons[i]), fui::BitmapMode::Contain,
                  fui::Paint::solid(fui::Color::Black));
    x = static_cast<int16_t>(x - kStripGap);
  }
  return key;
}

namespace {
std::atomic<bool> tickWanted{false};
}  // namespace

void requestTick() {
  tickWanted.store(true);
  activityManager.requestUpdate(true);
}

bool takeTick() { return tickWanted.exchange(false); }

uint32_t currentKey() {
  pim_weather::clearOfflineIfOnline();
  uint32_t date = 0;
  uint32_t seconds = 0;
  const uint8_t marks = PIM_SERVICE.statusMarks();
  return (PIM_SERVICE.localNow(date, seconds) ? pim::ui::statusStripKey(date, seconds, marks)
                                              : pim::ui::statusStripKey(0, 0, marks)) ^
         (pim_sync_job::bigStepRunning() ? kBigStepKey : 0);
}

bool dateAndTime(char* out, const size_t size, const char* time) {
  // halClock, like the clock text, so the two never disagree.
  struct tm local{};
  if (!halClock.localTime(local)) return false;
  const auto date = static_cast<uint32_t>((local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday);
  char dateText[pim::ui::kDateTextSize];
  pim::ui::formatDate(dateText, sizeof(dateText), date, pim::ui::DateStyle::Short,
                      PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames);
  snprintf(out, size, "%s %s", dateText, time);
  return true;
}

}  // namespace pim_strip

#endif  // CROSSPDA_PIM
