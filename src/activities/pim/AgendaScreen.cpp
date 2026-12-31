#if CROSSPDA_PIM

#include "AgendaScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimDateFormat.h>
#include <PimEventTime.h>
#include <PimList.h>
#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>

#include "PimLauncherIcons.h"
#include "PimListIcons.h"
#include "PimNavigation.h"
#include "PimRowText.h"
#include "PimService.h"
#include "PimStatusIcons.h"
#include "PimWeatherShared.h"
#include "activities/ActivityManager.h"
#include "components/icons/listIcons.h"

namespace fui = freeink::ui;
using pim::ui::AgendaEntry;
using pim_time::DeviceLocalTime;

namespace {

constexpr unsigned long kClockCheckMs = 5000;
constexpr int16_t kPad = 8;
constexpr int16_t kIconSlot = 24;  // the widest icon (the book)
constexpr int16_t kLineWidth = 2;
constexpr int16_t kDotSize = 8;
constexpr int16_t kNowDotSize = 14;
constexpr uint8_t kClockAlarmsView = 3;  // ClockScreen::View::Alarms

const fui::BitmapRef kAlarmIcon = fui::bitmapFromIcon(icon_pim_alarm_20);
const fui::BitmapRef kEventIcon = fui::bitmapFromIcon(icon_pim_event_20);
const fui::BitmapRef kTaskOpenIcon = fui::bitmapFromIcon(icon_pim_task_open_20);
const fui::BitmapRef kTaskDoneIcon = fui::bitmapFromIcon(icon_pim_task_done_20);
const fui::BitmapRef kTaskOverdueIcon = fui::bitmapFromIcon(icon_pim_task_overdue_20);
const fui::BitmapRef kNoteIcon = fui::bitmapFromIcon(icon_pim_note_20);
const fui::BitmapRef kBirthdayIcon = fui::bitmapFromIcon(icon_pim_birthday_20);
const fui::BitmapRef kAnniversaryIcon = fui::bitmapFromIcon(icon_pim_anniversary_20);
const fui::BitmapRef kBookIcon = fui::bitmapFromIcon(icon_book_24);

// The item's title, or Untitled.
pim::PString titleOf(const pim::RecordId& id) {
  const pim::ItemSummary* item = PIM_SERVICE.isOpen() ? PIM_SERVICE.store().summary(id) : nullptr;
  if (item == nullptr || item->title.empty()) return pim::PString(tr(STR_PIM_UNTITLED));
  return item->title;
}

pim::PString timeText(const uint16_t minute) {
  char text[16];
  pim::ui::formatTime(text, sizeof(text), minute, pim_rows::clock24h(), pim::ui::kEnglishDateNames);
  return pim::PString(text);
}

// The view for an item opened from the Agenda: its role first as the entry lists it.
uint8_t screenOf(const AgendaEntry::Kind kind) {
  switch (kind) {
    case AgendaEntry::Kind::Event:
      return PimNavigation::kScreenEventView;
    case AgendaEntry::Kind::Task:
    case AgendaEntry::Kind::TaskDone:
      return PimNavigation::kScreenTaskView;
    case AgendaEntry::Kind::Note:
      return PimNavigation::kScreenNoteView;
    case AgendaEntry::Kind::Target:
      return PimNavigation::kScreenProjectView;  // anchor time 0: its first tab
    default:
      return PimNavigation::kScreenContactView;
  }
}

}  // namespace

AgendaScreen::AgendaScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::ScrollAnchor& anchor)
    : PimScreen("PimAgenda", renderer, mappedInput, pim::ui::AppSlot::Today), startAnchor(anchor) {}

const char* AgendaScreen::title() const { return tr(STR_PIM_AGENDA); }

bool AgendaScreen::localNow(uint32_t& date, uint16_t& minute) {
  uint32_t seconds = 0;
  if (!PIM_SERVICE.localNow(date, seconds)) {
    date = 0;
    minute = 0;
    return false;
  }
  minute = static_cast<uint16_t>(seconds / 60);
  return true;
}

void AgendaScreen::onEnterScreen() {
  app.on(kContentAction, &AgendaScreen::onContentEvent, this);
  // The page kept in the history, if it was kept today.
  uint32_t keptDay = 0;
  int keptPage = 0;
  pim::ui::agendaPlace(startAnchor.time, keptDay, keptPage);
  restart();
  show(keptDay != 0 && keptDay == today ? keptPage : 0);
}

void AgendaScreen::loop() {
  // On the now page, a new day or an entry passing the current time starts
  // again at now; another page stays until the reader comes back to page 0.
  // Checked before the frame's input, which may leave the screen: the
  // history's top would then be another's.
  if (millis() - lastClockCheck >= kClockCheckMs) {
    lastClockCheck = millis();
    uint32_t now = 0;
    uint16_t minute = 0;
    localNow(now, minute);
    if (page == 0 && (now != today || (minute != nowMinute && timeline.entryPassed(nowMinute, minute)))) {
      showNow();
    }
  }
  PimScreen::loop();
}

void AgendaScreen::loadReading() {
  if (readingLoaded || today == 0) return;
  readingLoaded = true;
  // The reach back to tomorrow's start: openings are never in the future.
  const DeviceLocalTime time;
  const int64_t from = time.join(pim::ui::firstAgendaDay(today, filter), 0);
  const int64_t to = time.join(pim::addDays(today, 1), 0);
  if (!pim::ui::loadReading(PIM_SERVICE.fileSystem(), from, to, reading)) {
    LOG_ERR("PIM", "Agenda: reading log not read");
  }
}

void AgendaScreen::restart() {
  uint32_t now = 0;
  uint16_t minute = 0;
  localNow(now, minute);
  if (now != today) {
    readingLoaded = false;  // the reach moved
    reading.clear();
  }
  today = now;
  nowMinute = minute;
  filter = pim::ui::agendaFilter(PIM_SERVICE.settings().home.timeline);
  loadReading();
  loadWeather();
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  const int16_t height = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  rowsPerPage = static_cast<uint8_t>(std::clamp<int>(frame.content.height / std::max<int16_t>(height, 1), 4, kMaxRows));
  Row weather;
  const size_t futureRows = rowsPerPage - (weatherRow(weather) ? 1 : 0);
  timeline.reset(today, nowMinute, today != 0 ? pim::ui::firstAgendaDay(today, filter) : 0,
                 today != 0 ? pim::ui::lastAgendaDay(today, filter) : 0, futureRows, rowsPerPage,
                 [this](const uint32_t date, pim::PVector<AgendaEntry>& out) {
                   out.clear();
                   if (!PIM_SERVICE.isOpen()) return;
                   const unsigned long start = millis();
                   const DeviceLocalTime time;
                   const pim::ui::EventTimes times(time, &pim_time::tableRule);
                   pim::ui::AgendaDay in;
                   in.date = date;
                   in.today = today;
                   in.nowMinute = nowMinute;
                   in.alarms = &PIM_SERVICE.settings().clock.alarms;
                   in.reading = &reading;
                   pim::ui::buildAgendaDay(PIM_SERVICE.store(), times, filter, in, out);
                   LOG_DBG("PIM", "Agenda %lu: %u entries in %lu ms", static_cast<unsigned long>(date),
                           static_cast<unsigned>(out.size()), millis() - start);
                 });
}

void AgendaScreen::show(const int wanted) {
  pim::PVector<pim::ui::AgendaLine> lines;
  const int shown = timeline.show(wanted, lines);
  pim::PVector<Row> made;
  if (today == 0) {
    Row row;
    row.kind = Row::Kind::Message;
    row.label = tr(STR_PIM_UPDATE_CLOCK_NOT_SET);
    made.push_back(std::move(row));
  } else {
    Row weather;
    if (shown >= 0 && weatherRow(weather)) made.push_back(std::move(weather));
    for (const pim::ui::AgendaLine& line : lines) {
      switch (line.kind) {
        case pim::ui::AgendaLine::Kind::Day:
          made.push_back(dateRow(line.date));
          break;
        case pim::ui::AgendaLine::Kind::Now: {
          Row row;
          row.kind = Row::Kind::Now;
          row.label = tr(STR_PIM_NOW);
          made.push_back(std::move(row));
          break;
        }
        case pim::ui::AgendaLine::Kind::Entry:
          made.push_back(entryRow(line.entry, line.date));
          break;
      }
    }
  }
  const bool earlier = today != 0 && timeline.hasPage(shown - 1);
  const bool later = today != 0 && timeline.hasPage(shown + 1);
  {
    RenderLock lock;
    rows.swap(made);
    page = shown;
    canEarlier = earlier;
    canLater = later;
    laidOut = false;
  }
  if (!PIM_SERVICE.history().empty()) {
    pim::ui::ScrollAnchor anchor;
    // The now page keeps 0, so Back after midnight shows the new day's.
    anchor.time = pim::ui::agendaAnchor(today, shown);
    PIM_SERVICE.history().setAnchor(anchor);
  }
  app.clearTapFlash();
  requestUpdate();
}

AgendaScreen::Row AgendaScreen::dateRow(const uint32_t day) const {
  Row row;
  row.kind = Row::Kind::Date;
  char text[pim::ui::kDateTextSize];
  pim::ui::formatDate(text, sizeof(text), day, pim::ui::DateStyle::Long, PIM_SERVICE.settings().appearance.dateOrder,
                      pim::ui::kEnglishDateNames);
  row.label = text;
  if (day == today) {
    row.value = tr(STR_PIM_TODAY);
  } else if (day == pim::addDays(today, 1)) {
    row.value = tr(STR_PIM_TOMORROW);
  } else if (day == pim::addDays(today, -1)) {
    row.value = tr(STR_PIM_YESTERDAY);
  }
  row.screen = PimNavigation::kScreenCalendar;  // the Calendar's day
  row.date = day;
  return row;
}

bool AgendaScreen::weatherRow(Row& row) const {
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  const pim::ui::TimelineSettings& shown = PIM_SERVICE.settings().home.timeline;
  if (!shown.weatherHeaders || weather.source == pim::ui::WeatherSource::Off || !hasForecast || today == 0) {
    return false;
  }
  constexpr int64_t kHourMs = 3600000;
  const int hour = pim::ui::nearestHour(forecast, PIM_SERVICE.nowMs() + shown.weatherAheadHours * kHourMs);
  if (hour < 0) return false;
  const pim::ui::WeatherHour& at = forecast.hours[hour];
  row = Row{};
  row.kind = Row::Kind::Weather;
  row.screen = PimNavigation::kScreenWeather;
  row.symbol = pim::ui::weatherSymbol(at.code, at.isDay);
  uint32_t date = 0;
  uint16_t minute = 0;
  DeviceLocalTime().split(pim::ui::hourTime(forecast, hour), date, minute);
  row.time = timeText(minute);
  char temperature[16];
  pim::ui::formatTemperature(at.temperature, weather.temperature, true, temperature, sizeof(temperature));
  // With the forecast's age (spec pim-home): "12°C · 5 h old".
  char age[48];
  pim::ui::formatForecastAge(forecast.fetchedAt, PIM_SERVICE.nowMs(), tr(STR_PIM_AGE_OLD_FORMAT), nullptr, age,
                             sizeof(age));
  char value[72];
  pim::ui::joinWithDot(temperature, age, value, sizeof(value));
  row.value = value;
  row.label = rainLine.empty() ? pim::PString(tr(STR_PIM_WEATHER)) : rainLine;
  return true;
}

AgendaScreen::Row AgendaScreen::entryRow(const AgendaEntry& entry, const uint32_t day) const {
  Row row;
  if (entry.minute >= 0 && !entry.floating) row.time = timeText(static_cast<uint16_t>(entry.minute));
  switch (entry.kind) {
    case AgendaEntry::Kind::Alarm: {
      const auto& alarms = PIM_SERVICE.settings().clock.alarms;
      const pim::PString* label = entry.index < alarms.size() ? &alarms[entry.index].label : nullptr;
      row.label = label != nullptr && !label->empty() ? *label : pim::PString(tr(STR_PIM_ALARM));
      row.mark = Mark::Alarm;
      row.screen = PimNavigation::kScreenClock;
      row.date = kClockAlarmsView;
      return row;
    }
    case AgendaEntry::Kind::Reading:
      if (entry.index < reading.size()) {
        const pim::ui::ReadingOpen& open = reading[entry.index];
        row.label = open.title.empty() ? open.path : open.title;
      }
      row.mark = Mark::Reading;
      row.reading = true;
      row.index = entry.index;
      return row;
    case AgendaEntry::Kind::Birthday:
    case AgendaEntry::Kind::Anniversary: {
      char text[96];
      const bool birthday = entry.kind == AgendaEntry::Kind::Birthday;
      pim_rows::birthdayText(birthday, titleOf(entry.item).c_str(), text, sizeof(text));
      row.label = text;
      row.mark = birthday ? Mark::Birthday : Mark::Anniversary;
      break;
    }
    case AgendaEntry::Kind::Target: {
      char text[96];
      pim_rows::targetText(titleOf(entry.item).c_str(), text, sizeof(text));
      row.label = text;
      row.mark = Mark::Target;
      break;
    }
    default:
      row.label = titleOf(entry.item);
      break;
  }
  row.item = entry.item;
  row.screen = screenOf(entry.kind);
  const pim::ItemSummary* s = PIM_SERVICE.isOpen() ? PIM_SERVICE.store().summary(entry.item) : nullptr;
  switch (entry.kind) {
    case AgendaEntry::Kind::Event:
      row.date = entry.occurrence;
      // A task with a time is listed as its occurrence, marked as a task.
      if (s != nullptr && s->has(pim::kRoleTask)) {
        row.mark = s->is(pim::ItemSummary::kDone) ? Mark::TaskDone : Mark::TaskOpen;
      } else {
        row.mark = Mark::Event;
      }
      if (entry.dayCount > 1 && entry.dayIndex > 0) {
        char dayOf[24];
        std::snprintf(dayOf, sizeof(dayOf), tr(STR_PIM_DAY_OF_FORMAT), static_cast<unsigned>(entry.dayIndex + 1),
                      static_cast<unsigned>(entry.dayCount));
        row.value = dayOf;
      } else if (entry.minute < 0) {
        row.time = tr(STR_PIM_ALL_DAY);
      }
      // An outdoor event's rain warning: the umbrella and the chance.
      if (const pim::ui::RainWarning* warning = warningFor(entry.item, entry.occurrence)) {
        if (warning->date == day) {
          char chance[8];
          std::snprintf(chance, sizeof(chance), "%u%%", warning->chance);
          row.mark = Mark::Rain;
          row.value = chance;
        }
      }
      break;
    case AgendaEntry::Kind::Task:
      row.mark = entry.dueDate != 0 && entry.dueDate < today ? Mark::TaskOverdue : Mark::TaskOpen;
      break;
    case AgendaEntry::Kind::TaskDone:
      row.mark = Mark::TaskDone;
      break;
    case AgendaEntry::Kind::Note:
      row.mark = Mark::Note;
      break;
    case AgendaEntry::Kind::Contact:
      row.mark = Mark::Contact;
      break;
    default:
      break;
  }
  return row;
}

void AgendaScreen::turnPage(const int direction) {
  if (direction < 0 ? !canEarlier : !canLater) return;
  if (page + direction == 0) {
    showNow();  // the Now line and floating tasks move on while away
    return;
  }
  show(page + direction);
}

const char* AgendaScreen::actionLabel(const uint8_t index) const {
  switch (index) {
    case 0:
      return tr(STR_PIM_EARLIER);  // drawn as an arrow
    case 1:
      return tr(STR_PIM_NOW);
    default:
      return tr(STR_PIM_LATER);
  }
}

bool AgendaScreen::actionEnabled(const uint8_t index) const {
  switch (index) {
    case 0:
      return canEarlier;
    case 1:
      return page != 0;
    default:
      return canLater;
  }
}

int8_t AgendaScreen::actionArrow(const uint8_t index) const {
  if (index == 0) return -1;
  return index == 2 ? 1 : 0;
}

void AgendaScreen::onAction(const uint8_t index) {
  if (index == 1) {
    showNow();
    return;
  }
  turnPage(index == 2 ? 1 : -1);
}

bool AgendaScreen::onButtonAction(const pim::ui::ButtonAction action) {
  using pim::ui::ButtonAction;
  switch (action) {
    case ButtonAction::Previous:
    case ButtonAction::Next:
      turnPage(action == ButtonAction::Next ? 1 : -1);
      return true;
    case ButtonAction::Today:
      // Already here: back to the now page.
      showNow();
      return true;
    default:
      return false;
  }
}

void AgendaScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  rowHeight = std::max<int16_t>(pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density), 1);
  area = content;
  laidOut = true;  // taps may use the rows now
  // One tap area for the page; onContentEvent() finds the row.
  screen.frame().hit(content, kContentAction, 0, fui::InputTouch);

  fui::TextStyle body = theme.bodyText;
  fui::TextStyle small = theme.smallText;
  const char* widest = pim_rows::clock24h() ? "00:00" : "12:00 PM";
  const int16_t timeWidth = std::max(target.measureText(small.font, widest, small).width,
                                     target.measureText(small.font, tr(STR_PIM_ALL_DAY), small).width);
  const auto left = static_cast<int16_t>(content.x + kPad);
  const auto right = static_cast<int16_t>(content.right() - kPad);
  const auto lineX = static_cast<int16_t>(left + timeWidth + kPad + kDotSize / 2);
  const auto textX = static_cast<int16_t>(lineX + kDotSize / 2 + kPad);

  // The thin vertical line through each run of entry and Now lines; it
  // runs on past the page's edges where the timeline goes on there.
  const auto onLine = [this](const size_t i) {
    return i < rows.size() && (rows[i].kind == Row::Kind::Entry || rows[i].kind == Row::Kind::Now);
  };
  const size_t shownRows = std::min<size_t>(rows.size(), kMaxRows);
  for (size_t i = 0; i < shownRows;) {
    if (!onLine(i)) {
      ++i;
      continue;
    }
    size_t last = i;
    while (last + 1 < shownRows && onLine(last + 1)) ++last;
    // A quarter row short of the run's ends, so even one entry shows a piece
    // of line and none reaches a day's separator; to the edge where the
    // timeline goes on past the page.
    const auto inset = static_cast<int16_t>(rowHeight / 4);
    const auto top =
        static_cast<int16_t>(content.y + static_cast<int16_t>(i) * rowHeight + (i == 0 && canEarlier ? 0 : inset));
    const auto bottom = static_cast<int16_t>(content.y + static_cast<int16_t>(last + 1) * rowHeight -
                                             (last + 1 == shownRows && canLater ? 0 : inset));
    target.fill(fui::Rect{static_cast<int16_t>(lineX - kLineWidth / 2), top, kLineWidth,
                          static_cast<int16_t>(std::max(bottom - top, 1))},
                ink);
    i = last + 1;
  }

  for (size_t i = 0; i < rows.size() && i < kMaxRows; ++i) {
    const Row& row = rows[i];
    const fui::Rect rect{content.x, static_cast<int16_t>(content.y + static_cast<int16_t>(i) * rowHeight),
                         content.width, rowHeight};
    int16_t valueWidth = 0;
    if (!row.value.empty()) {
      valueWidth = static_cast<int16_t>(target.measureText(body.font, row.value.c_str(), body).width + kPad);
      fui::TextStyle value = body;
      value.align = fui::TextAlign::Right;
      target.text(fui::Rect{left, rect.y, static_cast<int16_t>(right - left), rowHeight}, row.value.c_str(), value);
    }
    switch (row.kind) {
      case Row::Kind::Message: {
        fui::TextStyle style = body;
        style.align = fui::TextAlign::Center;
        target.text(fui::Rect{left, rect.y, static_cast<int16_t>(right - left), rowHeight}, row.label.c_str(), style);
        break;
      }
      case Row::Kind::Date:
      case Row::Kind::Weather: {
        fui::TextStyle style = body;
        style.bold = row.kind == Row::Kind::Date;
        fui::BitmapRef icon{};
        if (row.symbol != pim::ui::WeatherSymbol::None) {
          icon = pim_weather::symbolIcon(row.symbol);
        } else if (row.mark == Mark::Rain) {
          icon = pim_weather::markIcon(pim_weather::WeatherMark::Umbrella);
        }
        int16_t textLeft = left;
        if (row.kind == Row::Kind::Weather && !row.time.empty()) {
          // The forecast's hour, in the time column.
          fui::TextStyle time = small;
          time.align = fui::TextAlign::Right;
          target.text(fui::Rect{left, rect.y, timeWidth, rowHeight}, row.time.c_str(), time);
          textLeft = static_cast<int16_t>(textX - kPad);
        }
        if (row.kind == Row::Kind::Date && i > 0) {  // a rule between days
          target.fill(fui::Rect{left, rect.y, static_cast<int16_t>(right - left), 1},
                      fui::Paint::solid(fui::Color::LightGray));
        }
        pim_rows::drawIconText(
            target, fui::Rect{textLeft, rect.y, static_cast<int16_t>(right - textLeft - valueWidth), rowHeight}, icon,
            row.label.c_str(), style, kPad);
        break;
      }
      case Row::Kind::Now: {
        // A larger dot on the line, "Now" in bold and a rule to the right.
        const auto centreY = static_cast<int16_t>(rect.y + rowHeight / 2);
        target.fill(fui::Rect{static_cast<int16_t>(lineX - kNowDotSize / 2),
                              static_cast<int16_t>(centreY - kNowDotSize / 2), kNowDotSize, kNowDotSize},
                    ink, kNowDotSize / 2);
        fui::TextStyle style = body;
        style.bold = true;
        const int16_t labelWidth = target.measureText(style.font, row.label.c_str(), style).width;
        target.text(fui::Rect{textX, rect.y, labelWidth, rowHeight}, row.label.c_str(), style);
        const auto ruleX = static_cast<int16_t>(textX + labelWidth + kPad);
        if (ruleX < right)
          target.fill(fui::Rect{ruleX, static_cast<int16_t>(centreY - 1), static_cast<int16_t>(right - ruleX), 2}, ink);
        break;
      }
      case Row::Kind::Entry: {
        if (!row.time.empty()) {
          fui::TextStyle time = small;
          time.align = fui::TextAlign::Right;
          target.text(fui::Rect{left, rect.y, timeWidth, rowHeight}, row.time.c_str(), time);
        }
        const auto centreY = static_cast<int16_t>(rect.y + rowHeight / 2);
        target.fill(fui::Rect{static_cast<int16_t>(lineX - kDotSize / 2), static_cast<int16_t>(centreY - kDotSize / 2),
                              kDotSize, kDotSize},
                    ink, kDotSize / 2);
        fui::BitmapRef icon{};
        switch (row.mark) {
          case Mark::Alarm:
            icon = kAlarmIcon;
            break;
          case Mark::Event:
            icon = kEventIcon;
            break;
          case Mark::TaskOpen:
            icon = kTaskOpenIcon;
            break;
          case Mark::TaskDone:
            icon = kTaskDoneIcon;
            break;
          case Mark::TaskOverdue:
            icon = kTaskOverdueIcon;
            break;
          case Mark::Note:
            icon = kNoteIcon;
            break;
          case Mark::Birthday:
            icon = kBirthdayIcon;
            break;
          case Mark::Anniversary:
            icon = kAnniversaryIcon;
            break;
          case Mark::Target:
            icon = pim_rows::targetFlagIcon();  // made here: a new global would add RAM
            break;
          case Mark::Reading:
            icon = kBookIcon;
            break;
          case Mark::Rain:
            icon = pim_weather::markIcon(pim_weather::WeatherMark::Umbrella);
            break;
          case Mark::Contact:
          case Mark::None:
            break;
        }
        const fui::Rect textRect{textX, rect.y, static_cast<int16_t>(right - textX - valueWidth), rowHeight};
        if (row.mark == Mark::Contact) {
          // The Contacts app's icon, at half size.
          const fui::Rect iconRect{textX, static_cast<int16_t>(centreY - 10), 20, 20};
          target.bitmap(iconRect, fui::bitmapFromIcon(icon_pim_contacts_40), fui::BitmapMode::Contain, ink);
        }
        pim_rows::drawIconText(target, textRect, icon, row.label.c_str(), body, kPad, kIconSlot);
        break;
      }
    }
  }
}

void AgendaScreen::onContentEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<AgendaScreen*>(user);
  int x = 0;
  int y = 0;
  if (!self->mappedInput.wasScreenTapped(x, y)) return;  // the tap being routed
  Row row;
  {
    RenderLock lock;
    if (!self->laidOut || y < self->area.y) return;
    const auto index = static_cast<size_t>((y - self->area.y) / self->rowHeight);
    if (index >= self->rows.size() || index >= kMaxRows) return;
    row = self->rows[index];
  }
  self->openRow(row);
}

void AgendaScreen::openRow(const Row& row) {
  if (row.reading) {
    if (row.index >= reading.size()) return;
    const std::string path(reading[row.index].path.c_str());
    app.clearTapFlash();
    PimNavigation::markReturn();
    activityManager.goToReader(path);
    return;
  }
  if (row.screen == 0) return;
  app.clearTapFlash();
  switch (row.screen) {
    case PimNavigation::kScreenCalendar:
      PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenCalendar, pim::ui::AppSlot::Calendar,
                              pim::RecordId{}, row.date);
      return;
    case PimNavigation::kScreenWeather:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenWeather);
      return;
    case PimNavigation::kScreenClock:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenClock, row.date);
      return;
    default:
      PimNavigation::openItem(renderer, mappedInput, static_cast<PimNavigation::ScreenKind>(row.screen),
                              pim::ui::AppSlot::Today, row.item, row.date);
      return;
  }
}

void AgendaScreen::loadWeather() {
  if (weatherLoaded) return;
  weatherLoaded = true;
  const unsigned long start = millis();
  hasForecast = pim_weather::loadDefaultForecast(forecast);
  LOG_DBG("PIM", "Agenda forecast: %s in %lu ms", hasForecast ? "read" : "none", millis() - start);
  if (!hasForecast) return;
  const DeviceLocalTime time;
  const int64_t now = PIM_SERVICE.nowMs();
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  // The rain answer for the next 24 hours; none if the forecast doesn't cover now.
  pim::ui::QuickAnswers answers;
  pim::ui::RainRule rule;
  rule.chance = weather.wetThreshold;
  if (today != 0 && pim::ui::quickAnswers(forecast, time, now, rule, answers)) {
    char text[96];
    pim::ui::formatRainAnswer(pim::ui::rainAnswer(forecast, answers, now), time, today, pim_rows::clock24h(),
                              pim::ui::kEnglishDateNames, tr(STR_PIM_DRY), tr(STR_PIM_RAIN_FROM_FORMAT),
                              tr(STR_PIM_RAIN_FROM_UNTIL_FORMAT), text, sizeof(text));
    rainLine = text;
  }
  if (PIM_SERVICE.isOpen()) {
    const pim::ui::EventTimes times(time, &pim_time::tableRule);
    pim::ui::rainWarnings(PIM_SERVICE.store(), forecast, times, weather.warnThreshold, now, warnings);
  }
}

const pim::ui::RainWarning* AgendaScreen::warningFor(const pim::RecordId& item, const uint32_t occurrence) const {
  for (const pim::ui::RainWarning& warning : warnings) {
    if (warning.item == item && warning.occurrence == occurrence) return &warning;
  }
  return nullptr;
}

#endif  // CROSSPDA_PIM
