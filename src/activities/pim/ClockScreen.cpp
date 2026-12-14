#if CROSSPDA_PIM

#include "ClockScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimDateFormat.h>
#include <PimFrameLayout.h>
#include <PimList.h>
#include <PimRecurrence.h>
#include <PimTimeZone.h>

#include <algorithm>
#include <array>
#include <climits>
#include <cstdio>
#include <cstring>

#include "PimClockIcons.h"
#include "PimDeviceTime.h"
#include "PimEditorActivity.h"
#include "PimNavigation.h"
#include "PimRowText.h"
#include "PimService.h"
#include "components/UIScale.h"
#include "fontIds.h"
#include "util/Timezones.h"

namespace fui = freeink::ui;
using pim::ui::Alarm;
using pim::ui::ClockSettings;
using pim::ui::ClockState;
using pim_time::DeviceLocalTime;

namespace {

constexpr int16_t kGap = 8;
constexpr int16_t kRuleWidth = 2;
constexpr int16_t kControlHeight = 64;
constexpr int16_t kControlWidth = 120;

const pim::ui::DateNames& names() { return pim::ui::kEnglishDateNames; }

const fui::BitmapRef kViewIcons[] = {
    fui::bitmapFromIcon(icon_clk_world_20),
    fui::bitmapFromIcon(icon_clk_stopwatch_20),
    fui::bitmapFromIcon(icon_clk_timer_20),
    fui::bitmapFromIcon(icon_clk_alarm_20),
};
constexpr int kViews = 4;

// In Control order.
const fui::BitmapRef kControlIcons[] = {
    fui::bitmapFromIcon(icon_clk_start_40), fui::bitmapFromIcon(icon_clk_pause_40),
    fui::bitmapFromIcon(icon_clk_lap_40),   fui::bitmapFromIcon(icon_clk_reset_40),
    fui::bitmapFromIcon(icon_clk_pause_40), fui::bitmapFromIcon(icon_clk_start_40),
    fui::bitmapFromIcon(icon_clk_cancel_40),
};

// Durations offered by New, in minutes, before the custom choice.
constexpr uint16_t kTimerMinutes[] = {1, 2, 3, 5, 10, 15, 20, 25, 30, 45, 60, 90, 120};
constexpr int kTimerChoices = sizeof(kTimerMinutes) / sizeof(kTimerMinutes[0]);

// Repeat choices before Custom: once, every day, Monday to Friday, the weekend.
constexpr uint8_t kRepeatChoices[] = {0, pim::ui::kEveryDay, 0x1F, 0x60};

bool validPlace(const uint8_t index) { return index < timezones::count(); }

// The world clock offers named places, not the fixed UTC+hh:mm entries.
bool namedPlace(const uint8_t index) {
  if (!validPlace(index)) return false;
  const char* name = timezones::table()[index].name;
  return !(std::strncmp(name, "UTC", 3) == 0 && name[3] != '\0');
}

pim::ui::ZoneTime zoneOf(const uint8_t index) {
  pim::ui::PosixZone zone;
  if (!validPlace(index) || !pim::ui::parsePosixZone(timezones::table()[index].posixTz, zone)) {
    pim::ui::parsePosixZone("UTC0", zone);
  }
  return pim::ui::ZoneTime(zone);
}

void clockText(const uint16_t minute, char* out, const size_t size) {
  pim::ui::formatTime(out, size, minute, pim_rows::clock24h(), names());
}

}  // namespace

ClockScreen::ClockScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint8_t startView)
    : PimScreen("PimClock", renderer, mappedInput, pim::ui::AppSlot::Today),
      view(static_cast<View>(std::min<uint8_t>(startView, kViews - 1))) {}

// Spec pim-clock "Clock screens are titled by function" (owner 2026-12-14).
const char* ClockScreen::title() const {
  switch (view) {
    case View::World:
      return tr(STR_PIM_WORLD_CLOCK);
    case View::Stopwatch:
      return tr(STR_PIM_STOPWATCH);
    case View::Timer:
      return tr(STR_PIM_TIMER);
    case View::Alarms:
      break;
  }
  return tr(STR_PIM_ALARM);
}

void ClockScreen::onEnterScreen() {
  app.on(kViewRowAction, &ClockScreen::onViewRowEvent, this);
  app.on(kRowAction, &ClockScreen::onRowEvent, this);
  app.on(kControlAction, &ClockScreen::onControlEvent, this);
  lastMinute = PIM_SERVICE.nowMs() / 60000;
  perPage = rowsPerPage(view);
}

// The world clock's top: the digits, then the date and zone lines.
int16_t ClockScreen::worldHeaderHeight() const {
  const int body = renderer.getLineHeight(uiScaleSpec().bodyFontId);
  return static_cast<int16_t>(kGap + renderer.getLineHeight(CLOCK_DIGITS_FONT_ID) + body * 2 + kGap * 2);
}

// Rows of places or alarms under the header, above the view row. On the
// loop task, so the action bar (drawn before the content) is right.
uint8_t ClockScreen::rowsPerPage(const View of) const {
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  int height = frame.content.height - pim::ui::kMinTouchSize;
  if (of == View::World) height -= worldHeaderHeight();
  const int16_t rowHeight = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  return static_cast<uint8_t>(std::clamp<int>(height / rowHeight, 1, kMaxRows));
}

void ClockScreen::loop() {
  const int64_t now = PIM_SERVICE.nowMs();
  if (now > 0) {
    const int64_t second = now / 1000;
    if (second != lastSecond) {
      lastSecond = second;
      const ClockState& state = PIM_SERVICE.settings().clockState;
      const bool running = (view == View::Stopwatch && pim::ui::stopwatchRunning(state)) ||
                           (view == View::Timer && pim::ui::timerState(state) == pim::ui::TimerState::Running);
      const int64_t minute = second / 60;
      if (running || (view == View::World && minute != lastMinute)) requestLiveUpdate();
      lastMinute = minute;
    }
  }
  PimScreen::loop();
}

void ClockScreen::show(const View to) {
  {
    RenderLock lock;
    view = to;
    pageFirst = 0;
    perPage = rowsPerPage(to);
  }
  if (!PIM_SERVICE.history().empty()) {
    pim::ui::ScrollAnchor anchor;
    anchor.time = static_cast<int64_t>(to);
    PIM_SERVICE.history().setAnchor(anchor);
  }
  app.clearTapFlash();
  requestUpdate();
}

void ClockScreen::saveSettings(const ClockSettings& changed) {
  if (!PIM_SERVICE.setClock(changed)) LOG_ERR("PIM", "Clock settings not saved");
  requestUpdate();
}

void ClockScreen::saveState(const ClockState& changed) {
  if (!PIM_SERVICE.setClockState(changed)) LOG_ERR("PIM", "Clock state not saved");
  requestUpdate();
}

int ClockScreen::rowCount() const {
  const ClockSettings& clock = PIM_SERVICE.settings().clock;
  if (view == View::World) return static_cast<int>(clock.places.size());
  if (view == View::Alarms) return static_cast<int>(clock.alarms.size());
  return 0;
}

void ClockScreen::turn(const int direction) {
  const int to = pageFirst + direction * perPage;
  if (to < 0 || to >= rowCount()) return;
  {
    RenderLock lock;
    pageFirst = to;
  }
  app.clearTapFlash();
  requestUpdate();
}

uint8_t ClockScreen::actionCount() const {
  switch (view) {
    case View::World:
    case View::Alarms:
      return 3;
    case View::Timer:
      return 1;
    case View::Stopwatch:
      break;
  }
  return 0;
}

const char* ClockScreen::actionLabel(const uint8_t index) const {
  if (actionCount() == 1) return tr(STR_PIM_NEW);
  switch (index) {
    case 0:
      return tr(STR_PIM_PREVIOUS);
    case 1:
      return tr(STR_PIM_NEW);
    default:
      return tr(STR_PIM_NEXT);
  }
}

bool ClockScreen::actionEnabled(const uint8_t index) const {
  const ClockSettings& clock = PIM_SERVICE.settings().clock;
  if (!PIM_SERVICE.isOpen()) return false;
  if (actionCount() == 1) return true;
  if (index == 1) {
    return view == View::World ? clock.places.size() < pim::ui::kMaxWorldPlaces
                               : clock.alarms.size() < pim::ui::kMaxAlarms;
  }
  return index == 0 ? pageFirst > 0 : pageFirst + perPage < rowCount();
}

void ClockScreen::onAction(const uint8_t index) {
  if (view == View::Timer) {
    newTimer();
    return;
  }
  if (index == 1) {
    if (view == View::World) {
      addPlace();
    } else {
      newAlarm();
    }
    return;
  }
  turn(index == 0 ? -1 : 1);
}

bool ClockScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action == pim::ui::ButtonAction::Previous || action == pim::ui::ButtonAction::Next) {
    turn(action == pim::ui::ButtonAction::Next ? 1 : -1);
    return true;
  }
  return false;
}

// World clock: the named places not yet added.
void ClockScreen::addPlace() {
  const ClockSettings& clock = PIM_SERVICE.settings().clock;
  if (clock.places.size() >= pim::ui::kMaxWorldPlaces) return;
  constexpr size_t kMaxChoices = 128;
  const char* labels[kMaxChoices];
  std::array<uint8_t, kMaxChoices> places{};
  int count = 0;
  const size_t total = std::min(timezones::count(), kMaxChoices);
  for (size_t i = 0; i < total; ++i) {
    const auto index = static_cast<uint8_t>(i);
    if (!namedPlace(index)) continue;
    if (std::find(clock.places.begin(), clock.places.end(), index) != clock.places.end()) continue;
    labels[count] = timezones::table()[i].name;
    places[count++] = index;
  }
  if (count == 0) return;
  showOptions(tr(STR_TIMEZONE), labels, count, 0, [this, places, count](const int choice) {
    if (choice < 0 || choice >= count) return;
    ClockSettings changed = PIM_SERVICE.settings().clock;
    if (pim::ui::addWorldPlace(changed, places[choice])) saveSettings(changed);
  });
}

void ClockScreen::tapPlace(const size_t index) {
  const ClockSettings& clock = PIM_SERVICE.settings().clock;
  if (index >= clock.places.size()) return;
  // A place this firmware's table doesn't have can only be removed.
  const uint8_t place = clock.places[index];
  const char* title = validPlace(place) ? timezones::table()[place].name : "?";
  const char* labels[] = {tr(STR_PIM_MOVE_UP), tr(STR_PIM_MOVE_DOWN), tr(STR_PIM_REMOVE)};
  showOptions(title, labels, 3, 0, [this, index](const int choice) {
    ClockSettings changed = PIM_SERVICE.settings().clock;
    bool done = false;
    if (choice == 0 || choice == 1) {
      done = pim::ui::moveWorldPlace(changed, index, choice == 0 ? -1 : 1);
    } else if (choice == 2) {
      done = pim::ui::removeWorldPlace(changed, index);
    }
    if (done) saveSettings(changed);
  });
}

// The usual durations, then "Time...": hours, then minutes.
void ClockScreen::newTimer() {
  char texts[kTimerChoices + 1][24];
  const char* labels[kTimerChoices + 1];
  for (int i = 0; i < kTimerChoices; ++i) {
    timerDurationText(kTimerMinutes[i] * 60u, texts[i], sizeof(texts[i]));
    labels[i] = texts[i];
  }
  std::snprintf(texts[kTimerChoices], sizeof(texts[kTimerChoices]), "%s...", tr(STR_PIM_TIME));
  labels[kTimerChoices] = texts[kTimerChoices];
  showOptions(tr(STR_PIM_TIMER), labels, kTimerChoices + 1, 0, [this](const int choice) {
    if (choice >= 0 && choice < kTimerChoices) {
      startTimer(kTimerMinutes[choice] * 60u);
    } else if (choice == kTimerChoices) {
      customTimer();
    }
  });
}

void ClockScreen::customTimer() {
  char hours[24][8];
  const char* labels[24];
  for (int hour = 0; hour < 24; ++hour) {
    std::snprintf(hours[hour], sizeof(hours[hour]), "%d h", hour);
    labels[hour] = hours[hour];
  }
  showOptions(tr(STR_PIM_TIMER), labels, 24, 0, [this](const int hour) {
    if (hour < 0 || hour > 23) return;
    // 0 h 0 min is not a timer.
    const int first = hour == 0 ? 1 : 0;
    const int count = 60 - first;
    char minutes[60][16];
    const char* choices[60];
    for (int i = 0; i < count; ++i) {
      std::snprintf(minutes[i], sizeof(minutes[i]), tr(STR_SLEEP_TIMER_VALUE_FORMAT),
                    static_cast<unsigned>(first + i));
      choices[i] = minutes[i];
    }
    showOptions(tr(STR_PIM_MINUTES), choices, count, 0, [this, hour, first](const int choice) {
      if (choice < 0 || choice >= 60 - first) return;
      startTimer(static_cast<uint32_t>(hour * 3600 + (first + choice) * 60));
    });
  });
}

void ClockScreen::startTimer(const uint32_t seconds) {
  const int64_t now = PIM_SERVICE.nowMs();
  if (now <= 0) {
    showMessage(tr(STR_PIM_TIMER), tr(STR_PIM_UPDATE_CLOCK_NOT_SET));
    return;
  }
  ClockState changed = PIM_SERVICE.settings().clockState;
  if (!pim::ui::startTimer(changed, seconds, now)) return;
  saveState(changed);
  ClockSettings recent = PIM_SERVICE.settings().clock;
  pim::ui::addRecentTimer(recent, seconds);
  if (!pim::ui::sameClockSettings(recent, PIM_SERVICE.settings().clock)) saveSettings(recent);
}

void ClockScreen::newAlarm() {
  pickTime(
      tr(STR_PIM_TIME), 7 * 60,
      [this](const uint16_t minute) {
        Alarm alarm;
        alarm.minute = minute;
        ClockSettings changed = PIM_SERVICE.settings().clock;
        if (pim::ui::addAlarm(changed, alarm)) saveSettings(changed);
      },
      5);
}

void ClockScreen::tapAlarm(const size_t index) {
  const ClockSettings& clock = PIM_SERVICE.settings().clock;
  if (index >= clock.alarms.size()) return;
  const Alarm& alarm = clock.alarms[index];
  char title[pim::ui::kDateTextSize];
  clockText(alarm.minute, title, sizeof(title));
  // On or Off: the state it changes to.
  const char* labels[] = {tr(STR_PIM_TIME), tr(STR_PIM_REPEAT), tr(STR_PIM_LABEL),
                          alarm.on ? tr(STR_STATE_OFF) : tr(STR_STATE_ON), tr(STR_DELETE)};
  showOptions(title, labels, 5, 0, [this, index](const int choice) {
    const ClockSettings& current = PIM_SERVICE.settings().clock;
    if (index >= current.alarms.size()) return;
    switch (choice) {
      case 0:
        pickTime(
            tr(STR_PIM_TIME), current.alarms[index].minute,
            [this, index](const uint16_t minute) {
              ClockSettings changed = PIM_SERVICE.settings().clock;
              if (index >= changed.alarms.size()) return;
              Alarm edited = changed.alarms[index];
              edited.minute = minute;
              if (pim::ui::replaceAlarm(changed, index, edited)) saveSettings(changed);
            },
            5);
        break;
      case 1:
        pickRepeat(index);
        break;
      case 2:
        editLabel(index);
        break;
      case 3: {
        ClockSettings changed = current;
        Alarm edited = changed.alarms[index];
        edited.on = !edited.on;
        if (pim::ui::replaceAlarm(changed, index, edited)) saveSettings(changed);
        break;
      }
      case 4: {
        ClockSettings changed = current;
        if (pim::ui::removeAlarm(changed, index)) saveSettings(changed);
        break;
      }
      default:
        break;
    }
  });
}

void ClockScreen::pickRepeat(const size_t index) {
  const ClockSettings& clock = PIM_SERVICE.settings().clock;
  if (index >= clock.alarms.size()) return;
  char weekdays[24];
  char weekend[24];
  pim::ui::formatAlarmDays(0x1F, names(), "", "", weekdays, sizeof(weekdays));
  pim::ui::formatAlarmDays(0x60, names(), "", "", weekend, sizeof(weekend));
  const char* labels[] = {tr(STR_PIM_REPEAT_NONE), tr(STR_PIM_REPEAT_DAILY), weekdays, weekend,
                          tr(STR_PIM_REPEAT_OTHER)};
  const uint8_t days = clock.alarms[index].days;
  int current = 4;
  for (int i = 0; i < 4; ++i) {
    if (kRepeatChoices[i] == days) current = i;
  }
  showOptions(tr(STR_PIM_REPEAT), labels, 5, current, [this, index, days](const int choice) {
    if (choice < 0) return;
    if (choice == 4) {
      pickDays(index, days, 0);
      return;
    }
    ClockSettings changed = PIM_SERVICE.settings().clock;
    if (index >= changed.alarms.size()) return;
    Alarm alarm = changed.alarms[index];
    alarm.days = kRepeatChoices[choice];
    if (pim::ui::replaceAlarm(changed, index, alarm)) saveSettings(changed);
  });
}

// Custom repeat: each weekday On or Off, then Done.
void ClockScreen::pickDays(const size_t index, const uint8_t days, const int shown) {
  char texts[7][32];
  const char* labels[8];
  for (int day = 0; day < 7; ++day) {
    std::snprintf(texts[day], sizeof(texts[day]), "%s: %s", names().weekdays[day],
                  (days & (1u << day)) != 0 ? tr(STR_STATE_ON) : tr(STR_STATE_OFF));
    labels[day] = texts[day];
  }
  labels[7] = tr(STR_DONE);
  showOptions(tr(STR_PIM_REPEAT_OTHER), labels, 8, shown, [this, index, days](const int choice) {
    if (choice < 0) return;
    if (choice < 7) {
      pickDays(index, static_cast<uint8_t>(days ^ (1u << choice)), choice);
      return;
    }
    ClockSettings changed = PIM_SERVICE.settings().clock;
    if (index >= changed.alarms.size()) return;
    Alarm alarm = changed.alarms[index];
    alarm.days = days;
    if (pim::ui::replaceAlarm(changed, index, alarm)) saveSettings(changed);
  });
}

void ClockScreen::editLabel(const size_t index) {
  const ClockSettings& clock = PIM_SERVICE.settings().clock;
  if (index >= clock.alarms.size()) return;
  const pim::PString& label = clock.alarms[index].label;
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_LABEL),
                                                       std::string(label.c_str(), label.size()),
                                                       PimEditorActivity::Mode::Title, pim::ui::kAlarmLabelMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: alarm label keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, index](const ActivityResult& result) {
    if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    ClockSettings changed = PIM_SERVICE.settings().clock;
    if (index >= changed.alarms.size()) return;
    Alarm alarm = changed.alarms[index];
    alarm.label.assign(text.c_str(), pim::ui::utf8Cut(text.c_str(), text.size(), pim::ui::kAlarmLabelMax));
    if (pim::ui::replaceAlarm(changed, index, alarm)) saveSettings(changed);
  });
}

void ClockScreen::control(const Control which) {
  const int64_t now = PIM_SERVICE.nowMs();
  if (now <= 0) {
    showMessage(tr(STR_CLOCK), tr(STR_PIM_UPDATE_CLOCK_NOT_SET));
    return;
  }
  ClockState changed = PIM_SERVICE.settings().clockState;
  switch (which) {
    case Control::Start:
      if (view == View::Timer) {
        startTimer(changed.timerSeconds);
        return;
      }
      pim::ui::startStopwatch(changed, now);
      break;
    case Control::Stop:
      pim::ui::stopStopwatch(changed, now);
      break;
    case Control::Lap:
      if (!pim::ui::lapStopwatch(changed, now)) return;
      break;
    case Control::Reset:
      pim::ui::resetStopwatch(changed);
      break;
    case Control::Pause:
      pim::ui::pauseTimer(changed, now);
      break;
    case Control::Resume:
      pim::ui::resumeTimer(changed, now);
      break;
    case Control::Cancel:
      pim::ui::cancelTimer(changed);
      break;
  }
  app.clearTapFlash();
  saveState(changed);
}

bool ClockScreen::liveArea(fui::Rect& out) const {
  if (liveRect.width <= 0 || liveRect.height <= 0) return false;
  out = liveRect;
  return true;
}

void ClockScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  liveRect = fui::Rect{};
  const fui::Rect row{content.x, static_cast<int16_t>(content.bottom() - pim::ui::kMinTouchSize), content.width,
                      pim::ui::kMinTouchSize};
  drawViewRow(screen, row);
  screen.take(fui::LayoutAnchor::Bottom, pim::ui::kMinTouchSize);
  const fui::Rect area{content.x, content.y, content.width, static_cast<int16_t>(row.y - content.y)};
  switch (view) {
    case View::World:
      drawWorld(screen, area);
      break;
    case View::Stopwatch:
      drawStopwatch(screen, area);
      break;
    case View::Timer:
      drawTimer(screen, area);
      break;
    case View::Alarms:
      drawAlarms(screen, area);
      break;
  }
}

void ClockScreen::drawViewRow(UiScreen& screen, const fui::Rect row) const {
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.selected.background = fui::Paint::solid(fui::Color::Black);
  styles.selected.foreground = fui::Paint::solid(fui::Color::White);
  styles.active = styles.selected;
  for (int i = 0; i < kViews; ++i) {
    fui::ButtonProps button;
    button.icon = kViewIcons[i];
    button.action = kViewRowAction;
    button.value = static_cast<int16_t>(i);
    button.state = static_cast<int>(view) == i ? fui::StateSelected : fui::StateNormal;
    button.styles = styles;
    button.borderEdges = fui::EdgesNone;
    button.minTouchSize = pim::ui::kMinTouchSize;
    const auto x = static_cast<int16_t>(row.x + row.width * i / kViews);
    const auto right = static_cast<int16_t>(row.x + row.width * (i + 1) / kViews);
    screen.button(button, fui::Rect{x, static_cast<int16_t>(row.y + kRuleWidth), static_cast<int16_t>(right - x),
                                    static_cast<int16_t>(row.height - kRuleWidth)});
  }
  screen.target().fill(fui::Rect{row.x, row.y, row.width, kRuleWidth}, fui::Paint::solid(fui::Color::Black));
}

fui::Rect ClockScreen::drawBigText(const fui::Rect area, const char* digits, const char* suffix,
                                   const fui::TextStyle& suffixStyle, UiScreen& screen) const {
  // The large digits font has only 0-9 : . - and space, so a suffix (AM,
  // PM) is drawn after it in the body font. Drawn with the renderer: the
  // SDK's text has only the theme's three sizes.
  const auto height = static_cast<int16_t>(renderer.getLineHeight(CLOCK_DIGITS_FONT_ID));
  const int width = renderer.getTextWidth(CLOCK_DIGITS_FONT_ID, digits);
  const bool withSuffix = suffix != nullptr && suffix[0] != '\0';
  const int suffixWidth =
      withSuffix ? screen.target().measureText(suffixStyle.font, suffix, suffixStyle).width + kGap : 0;
  const int x = area.x + (area.width - width - suffixWidth) / 2;
  renderer.drawText(CLOCK_DIGITS_FONT_ID, x, area.y, digits, true);
  if (withSuffix) {
    const int16_t line = screen.target().lineHeight(suffixStyle.font);
    screen.target().text(fui::Rect{static_cast<int16_t>(x + width + kGap),
                                   static_cast<int16_t>(area.y + height * 3 / 4 - line), static_cast<int16_t>(suffixWidth),
                                   line},
                         suffix, suffixStyle);
  }
  return fui::Rect{area.x, area.y, area.width, height};
}

int16_t ClockScreen::drawControls(UiScreen& screen, const fui::Rect area, const int16_t y, const Control* controls,
                                  const bool* enabled, const int count) const {
  const int16_t width = kControlWidth;
  const auto total = static_cast<int16_t>(count * width + (count - 1) * kGap * 3);
  auto x = static_cast<int16_t>(area.x + (area.width - total) / 2);
  for (int i = 0; i < count; ++i) {
    fui::ButtonProps button;
    button.icon = kControlIcons[static_cast<int>(controls[i])];
    button.action = kControlAction;
    button.value = static_cast<int16_t>(controls[i]);
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.radius = 8;
    button.enabled = enabled[i];
    const fui::Rect rect{x, y, width, kControlHeight};
    screen.button(button, rect);
    if (!enabled[i]) greyOut(rect);
    x = static_cast<int16_t>(x + width + kGap * 3);
  }
  return static_cast<int16_t>(y + kControlHeight);
}

// The local time, date and zone, then the places: name, difference, time.
void ClockScreen::drawWorld(UiScreen& screen, const fui::Rect area) {
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();
  const int64_t now = PIM_SERVICE.nowMs();
  const DeviceLocalTime local;
  uint32_t today = 0;
  uint16_t minute = 0;
  char digits[16] = "--:--";
  const char* suffix = nullptr;
  if (now > 0) {
    local.split(now, today, minute);
    const int hour = minute / 60;
    if (pim_rows::clock24h()) {
      std::snprintf(digits, sizeof(digits), "%02d:%02d", hour, minute % 60);
    } else {
      std::snprintf(digits, sizeof(digits), "%d:%02d", hour % 12 == 0 ? 12 : hour % 12, minute % 60);
      suffix = hour < 12 ? names().am : names().pm;
    }
  }
  fui::TextStyle centred = theme.bodyText;
  centred.align = fui::TextAlign::Center;
  auto y = static_cast<int16_t>(area.y + kGap);
  const fui::Rect big = drawBigText(fui::Rect{area.x, y, area.width, area.height}, digits, suffix, theme.bodyText,
                                    screen);
  y = big.bottom();
  const int16_t line = target.lineHeight(centred.font);
  char text[64];
  if (today != 0) {
    pim::ui::formatDate(text, sizeof(text), today, pim::ui::DateStyle::Long,
                        PIM_SERVICE.settings().appearance.dateOrder, names());
    target.text(fui::Rect{area.x, y, area.width, line}, text, centred);
  }
  y = static_cast<int16_t>(y + line);
  target.text(fui::Rect{area.x, y, area.width, line}, timezones::table()[timezones::activeIndex()].name, centred);
  y = static_cast<int16_t>(area.y + worldHeaderHeight());
  // Each minute, the times and the date above are pushed again.
  liveRect = fui::Rect{area.x, area.y, area.width, static_cast<int16_t>(area.bottom() - area.y)};

  const ClockSettings& clock = PIM_SERVICE.settings().clock;
  const int16_t rowHeight = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  if (clock.places.empty()) return;
  fui::ListItem items[kMaxRows];
  char differences[kMaxRows][24];
  char times[kMaxRows][32];
  int count = 0;
  for (int i = pageFirst; i < static_cast<int>(clock.places.size()) && count < perPage; ++i) {
    const uint8_t place = clock.places[i];
    fui::ListItem& item = items[count];
    item.actionValue = static_cast<int16_t>(i);
    if (!validPlace(place)) {
      // From a newer firmware's table: only removable here.
      item.label = "?";
      ++count;
      continue;
    }
    item.label = timezones::table()[place].name;
    if (now > 0) {
      const pim::ui::ZoneTime zone = zoneOf(place);
      pim::ui::formatZoneDifference(zone.offsetAt(now) - local.zoneTime().offsetAt(now), differences[count],
                                    sizeof(differences[count]));
      uint32_t date = 0;
      uint16_t at = 0;
      zone.split(now, date, at);
      char clockAt[pim::ui::kDateTextSize];
      clockText(at, clockAt, sizeof(clockAt));
      // The weekday too when it is another day there.
      if (date != today) {
        std::snprintf(times[count], sizeof(times[count]), "%s %s", names().weekdays[pim::weekdayOf(date)], clockAt);
      } else {
        std::snprintf(times[count], sizeof(times[count]), "%s", clockAt);
      }
      item.subtitle = differences[count];
      item.value = times[count];
    }
    ++count;
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(count);
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = theme.bodyText;
  props.rowHeight = rowHeight;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.take(fui::LayoutAnchor::Top, static_cast<int16_t>(y - area.y));
  screen.list(props);
}

// The elapsed time, the controls, then the laps, newest first.
void ClockScreen::drawStopwatch(UiScreen& screen, const fui::Rect area) {
  const ClockState& state = PIM_SERVICE.settings().clockState;
  const int64_t now = PIM_SERVICE.nowMs();
  const bool running = pim::ui::stopwatchRunning(state);
  const int64_t elapsed = pim::ui::stopwatchElapsed(state, now);
  char text[24];
  pim::ui::formatDuration(elapsed, !running, text, sizeof(text));
  auto y = static_cast<int16_t>(area.y + kGap * 2);
  liveRect = drawBigText(fui::Rect{area.x, y, area.width, area.height}, text, nullptr, screen.theme().bodyText, screen);
  y = static_cast<int16_t>(liveRect.bottom() + kGap * 2);
  Control controls[2];
  bool enabled[2] = {true, true};
  int count = 0;
  if (running) {
    controls[count++] = Control::Stop;
    enabled[count] = state.laps.size() < pim::ui::kMaxLaps;
    controls[count++] = Control::Lap;
  } else {
    controls[count++] = Control::Start;
    if (elapsed > 0) controls[count++] = Control::Reset;
  }
  y = static_cast<int16_t>(drawControls(screen, area, y, controls, enabled, count) + kGap * 2);

  if (state.laps.empty()) return;
  const int16_t rowHeight = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  const int fit = std::clamp<int>((area.bottom() - y) / rowHeight, 0, kMaxRows);
  fui::ListItem items[kMaxRows];
  char labels[kMaxRows][32];
  char totals[kMaxRows][24];
  int shown = 0;
  for (int lap = static_cast<int>(state.laps.size()) - 1; lap >= 0 && shown < fit; --lap) {
    const uint32_t total = state.laps[lap];
    const uint32_t split = lap > 0 ? total - std::min(total, state.laps[lap - 1]) : total;
    char splitText[16];
    pim::ui::formatDuration(split, true, splitText, sizeof(splitText));
    std::snprintf(labels[shown], sizeof(labels[shown]), "%d.  %s", lap + 1, splitText);
    pim::ui::formatDuration(total, true, totals[shown], sizeof(totals[shown]));
    items[shown].label = labels[shown];
    items[shown].value = totals[shown];
    items[shown].enabled = false;
    ++shown;
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(shown);
  props.action = fui::NO_ACTION;
  props.inputMask = fui::InputTouch;
  props.labelText = screen.theme().bodyText;
  props.rowHeight = rowHeight;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.take(fui::LayoutAnchor::Top, static_cast<int16_t>(y - area.y));
  screen.list(props);
}

// The time left (or the last duration when idle), when it ends, the
// controls, then the recent durations for one tap.
void ClockScreen::drawTimer(UiScreen& screen, const fui::Rect area) {
  fui::DrawTarget& target = screen.target();
  const ClockState& state = PIM_SERVICE.settings().clockState;
  const int64_t now = PIM_SERVICE.nowMs();
  const pim::ui::TimerState timer = pim::ui::timerState(state);
  const int64_t left = timer == pim::ui::TimerState::Idle ? static_cast<int64_t>(state.timerSeconds) * 1000
                                                          : pim::ui::timerRemaining(state, now);
  char text[48];
  if (timer == pim::ui::TimerState::Running && now <= 0) {
    std::snprintf(text, sizeof(text), "--:--");
  } else {
    // Rounded up, so a 25:00 timer starts at 25:00 and ends at 0:00.
    pim::ui::formatDuration((left + 999) / 1000 * 1000, false, text, sizeof(text));
  }
  auto y = static_cast<int16_t>(area.y + kGap * 2);
  const fui::Rect big =
      drawBigText(fui::Rect{area.x, y, area.width, area.height}, text, nullptr, screen.theme().bodyText, screen);
  if (timer == pim::ui::TimerState::Running) liveRect = big;
  y = big.bottom();
  fui::TextStyle centred = screen.theme().bodyText;
  centred.align = fui::TextAlign::Center;
  const int16_t line = target.lineHeight(centred.font);
  if (timer == pim::ui::TimerState::Running) {
    uint32_t date = 0;
    uint32_t seconds = 0;
    PimService::localTime(state.timerEnd, date, seconds);
    char at[pim::ui::kDateTextSize];
    clockText(static_cast<uint16_t>(seconds / 60), at, sizeof(at));
    std::snprintf(text, sizeof(text), "%s %s", tr(STR_PIM_ENDS_AT), at);
    target.text(fui::Rect{area.x, y, area.width, line}, text, centred);
  }
  y = static_cast<int16_t>(y + line + kGap);
  Control controls[2];
  const bool enabled[2] = {true, true};
  int count = 0;
  switch (timer) {
    case pim::ui::TimerState::Running:
      controls[count++] = Control::Pause;
      controls[count++] = Control::Cancel;
      break;
    case pim::ui::TimerState::Paused:
      controls[count++] = Control::Resume;
      controls[count++] = Control::Cancel;
      break;
    case pim::ui::TimerState::Idle:
      if (state.timerSeconds > 0) controls[count++] = Control::Start;
      break;
  }
  if (count > 0) y = static_cast<int16_t>(drawControls(screen, area, y, controls, enabled, count) + kGap * 2);

  const ClockSettings& clock = PIM_SERVICE.settings().clock;
  if (timer != pim::ui::TimerState::Idle || clock.recentTimers.empty()) return;
  fui::ListItem items[pim::ui::kMaxRecentTimers];
  char texts[pim::ui::kMaxRecentTimers][16];
  int shown = 0;
  for (size_t i = 0; i < clock.recentTimers.size() && i < pim::ui::kMaxRecentTimers; ++i) {
    timerDurationText(clock.recentTimers[i], texts[shown], sizeof(texts[shown]));
    items[shown].label = texts[shown];
    items[shown].icon = kViewIcons[static_cast<int>(View::Timer)];
    items[shown].actionValue = static_cast<int16_t>(i);
    ++shown;
  }
  items[0].sectionHeading = tr(STR_PIM_RECENT);
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(shown);
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = screen.theme().bodyText;
  props.rowHeight = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.take(fui::LayoutAnchor::Top, static_cast<int16_t>(y - area.y));
  screen.list(props);
}

// Each alarm: its time, days and label, and whether it is on.
void ClockScreen::drawAlarms(UiScreen& screen, const fui::Rect area) {
  const ClockSettings& clock = PIM_SERVICE.settings().clock;
  const int16_t rowHeight = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  if (clock.alarms.empty()) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    screen.target().text(area, tr(STR_NONE_OPT), style);
    return;
  }
  fui::ListItem items[kMaxRows];
  char times[kMaxRows][pim::ui::kDateTextSize];
  char details[kMaxRows][pim::ui::kAlarmLabelMax + 40];
  int count = 0;
  for (int i = pageFirst; i < static_cast<int>(clock.alarms.size()) && count < perPage; ++i) {
    const Alarm& alarm = clock.alarms[i];
    clockText(alarm.minute, times[count], sizeof(times[count]));
    pim::ui::formatAlarmDays(alarm.days, names(), tr(STR_PIM_REPEAT_DAILY), tr(STR_PIM_REPEAT_NONE), details[count],
                             sizeof(details[count]));
    if (!alarm.label.empty()) {
      const size_t used = std::strlen(details[count]);
      std::snprintf(details[count] + used, sizeof(details[count]) - used, "  %s", alarm.label.c_str());
    }
    fui::ListItem& item = items[count];
    item.label = times[count];
    item.subtitle = details[count];
    item.bold = true;
    item.toggle = true;
    item.toggleChecked = alarm.on;
    item.actionValue = static_cast<int16_t>(i);
    ++count;
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(count);
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = screen.theme().bodyText;
  props.rowHeight = rowHeight;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.list(props);
}

void ClockScreen::onViewRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ClockScreen*>(user);
  self->show(static_cast<View>(std::clamp<int>(event.value, 0, kViews - 1)));
}

void ClockScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ClockScreen*>(user);
  if (event.value < 0) return;
  const auto index = static_cast<size_t>(event.value);
  switch (self->view) {
    case View::World:
      self->tapPlace(index);
      break;
    case View::Alarms:
      self->tapAlarm(index);
      break;
    case View::Timer: {
      const ClockSettings& clock = PIM_SERVICE.settings().clock;
      if (index < clock.recentTimers.size()) self->startTimer(clock.recentTimers[index]);
      break;
    }
    case View::Stopwatch:
      break;
  }
}

void ClockScreen::onControlEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ClockScreen*>(user);
  if (event.value < 0 || event.value > static_cast<int>(Control::Cancel)) return;
  self->control(static_cast<Control>(event.value));
}

#endif  // CROSSPDA_PIM
