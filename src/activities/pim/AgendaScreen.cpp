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

constexpr unsigned long kDayCheckMs = 5000;
constexpr int16_t kPad = 8;
constexpr int16_t kIconSlot = 24;  // the widest icon (the book)
constexpr int16_t kLineWidth = 2;
constexpr int16_t kDotSize = 8;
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
  localNow(today, nowMinute);
  // A page kept in the history, if it is still within the reach.
  uint32_t kept = 0;
  uint8_t keptPart = 0;
  pim::ui::agendaPlace(startAnchor.time, kept, keptPart);
  filter = pim::ui::agendaFilter(PIM_SERVICE.settings().home.timeline);
  if (today != 0 && kept >= pim::ui::firstAgendaDay(today, filter) && kept <= pim::ui::lastAgendaDay(today, filter)) {
    show(kept, keptPart);
  } else {
    showToday();
  }
}

void AgendaScreen::loop() {
  // A new day moves today's page on. Checked before the frame's input,
  // which may leave the screen: the history's top would then be another's.
  if (millis() - lastDayCheck >= kDayCheckMs) {
    lastDayCheck = millis();
    uint32_t now = 0;
    uint16_t minute = 0;
    localNow(now, minute);
    if (now != today) {
      const bool wasToday = date == today;
      today = now;
      nowMinute = minute;
      readingLoaded = false;  // the reach moved
      reading.clear();
      if (wasToday || today == 0) {
        showToday();
      } else {
        show(date, part);
      }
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

void AgendaScreen::show(uint32_t day, uint8_t wanted) {
  const unsigned long start = millis();
  // Each page is built for now: today's tasks sit at the current minute.
  uint32_t now = 0;
  localNow(now, nowMinute);
  if (now != today) {
    if (day == today) day = now;  // today's page stays today's
    today = now;
    readingLoaded = false;  // the reach moved
    reading.clear();
  }
  filter = pim::ui::agendaFilter(PIM_SERVICE.settings().home.timeline);
  if (today == 0) day = 0;
  if (day != 0) {
    day = std::max(day, pim::ui::firstAgendaDay(today, filter));
    day = std::min(day, pim::ui::lastAgendaDay(today, filter));
  }
  loadReading();
  loadWeather();
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  const int16_t height = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  rowsPerPage = static_cast<uint8_t>(std::clamp<int>(frame.content.height / std::max<int16_t>(height, 1), 4, kMaxRows));

  pim::PVector<Row> made;
  pim::PVector<AgendaEntry> entries;
  if (day != 0 && PIM_SERVICE.isOpen()) {
    const DeviceLocalTime time;
    const pim::ui::EventTimes times(time, &pim_time::tableRule);
    pim::ui::AgendaDay in;
    in.date = day;
    in.today = today;
    in.nowMinute = nowMinute;
    in.alarms = &PIM_SERVICE.settings().clock.alarms;
    in.reading = &reading;
    pim::ui::buildAgendaDay(PIM_SERVICE.store(), times, filter, in, entries);
  }
  addHeaderRows(day, made);
  // At least three lines are left for the entries (see agendaPart()).
  const size_t entryRows = rowsPerPage > made.size() + 3 ? rowsPerPage - made.size() : 3;
  uint8_t shownPart = wanted;
  if (wanted == kNowPart) {
    shownPart = day == today
                    ? static_cast<uint8_t>(std::min<size_t>(
                          pim::ui::agendaPartOf(entries.size(), entryRows, pim::ui::agendaNowIndex(entries, nowMinute)),
                          UINT8_MAX - 1))
                    : 0;
  }
  shownPart = static_cast<uint8_t>(
      std::min<size_t>({shownPart, pim::ui::agendaPartCount(entries.size(), entryRows) - 1, pim::ui::kMaxAgendaPart}));
  const pim::ui::AgendaPart at = pim::ui::agendaPart(entries.size(), entryRows, shownPart);
  if (at.earlier) {
    Row row;
    row.kind = Row::Kind::Earlier;
    row.label = tr(STR_PIM_EARLIER);
    made.push_back(std::move(row));
  }
  for (size_t i = at.first; i < at.first + at.count; ++i) made.push_back(entryRow(entries[i], day));
  if (at.more > 0) {
    Row row;
    row.kind = Row::Kind::More;
    char more[24];
    std::snprintf(more, sizeof(more), tr(STR_PIM_MORE_FORMAT), static_cast<unsigned>(at.more));
    row.label = more;
    made.push_back(std::move(row));
  }
  LOG_DBG("PIM", "Agenda %lu: %u entries in %lu ms", static_cast<unsigned long>(day),
          static_cast<unsigned>(entries.size()), millis() - start);
  {
    RenderLock lock;
    rows.swap(made);
    date = day;
    part = shownPart;
    onToday = day == today;
    canEarlier = day != 0 && day > pim::ui::firstAgendaDay(today, filter);
    canLater = day != 0 && day < pim::ui::lastAgendaDay(today, filter);
    laidOut = false;
  }
  if (!PIM_SERVICE.history().empty()) {
    pim::ui::ScrollAnchor anchor;
    // Today opened at now keeps 0, so Back after midnight shows the new today.
    anchor.time = wanted == kNowPart ? 0 : pim::ui::agendaAnchor(day, shownPart);
    PIM_SERVICE.history().setAnchor(anchor);
  }
  app.clearTapFlash();
  requestUpdate();
}

void AgendaScreen::addHeaderRows(const uint32_t day, pim::PVector<Row>& out) const {
  Row dateRow;
  dateRow.kind = Row::Kind::Date;
  if (day != 0) {
    char text[pim::ui::kDateTextSize];
    pim::ui::formatDate(text, sizeof(text), day, pim::ui::DateStyle::Long, PIM_SERVICE.settings().appearance.dateOrder,
                        pim::ui::kEnglishDateNames);
    dateRow.label = text;
    if (day == today) {
      dateRow.value = tr(STR_PIM_TODAY);
    } else if (day == pim::addDays(today, 1)) {
      dateRow.value = tr(STR_PIM_TOMORROW);
    } else if (day == pim::addDays(today, -1)) {
      dateRow.value = tr(STR_PIM_YESTERDAY);
    }
    dateRow.screen = PimNavigation::kScreenCalendar;  // the Calendar's day
    dateRow.date = day;
  } else {
    dateRow.label = tr(STR_PIM_UPDATE_CLOCK_NOT_SET);
  }
  out.push_back(std::move(dateRow));

  // The day's weather (spec pim-weather), if turned on and forecast.
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  const bool weatherOn = PIM_SERVICE.settings().home.timeline.weatherHeaders &&
                         weather.source != pim::ui::WeatherSource::Off && hasForecast && day != 0;
  // The header leaves at least three lines for the entries.
  const size_t maxHeader = rowsPerPage > 3 ? rowsPerPage - 3u : 1u;
  const pim::ui::WeatherDay* forecastDay = weatherOn ? pim::ui::weatherDay(forecast, day) : nullptr;
  if (forecastDay != nullptr && out.size() < maxHeader) {
    Row row;
    row.kind = Row::Kind::Weather;
    row.screen = PimNavigation::kScreenWeather;
    char summary[32];
    pim::ui::formatDaySummary(*forecastDay, weather.temperature, summary, sizeof(summary));
    row.label = summary;
    row.symbol = pim::ui::weatherSymbol(forecastDay->code);
    if (day == today) {
      // Now: the nearest hour's symbol and temperature, and the rain answer.
      const int hour = pim::ui::nearestHour(forecast, PIM_SERVICE.nowMs());
      if (hour >= 0) {
        row.symbol = pim::ui::weatherSymbol(forecast.hours[hour].code, forecast.hours[hour].isDay);
        char temperature[16];
        pim::ui::formatTemperature(forecast.hours[hour].temperature, weather.temperature, true, temperature,
                                   sizeof(temperature));
        row.value = temperature;
      }
      if (!rainLine.empty()) {
        row.label += "  ";
        row.label += rainLine;
      }
    }
    out.push_back(std::move(row));
  }

  // Today: rain warnings for outdoor events on later days (today's are on
  // their entries).
  if (day != today || !weatherOn) return;
  uint8_t shown = 0;
  for (const pim::ui::RainWarning& warning : warnings) {
    if (warning.date == today) continue;
    if (shown++ == kMaxWarningRows || out.size() >= maxHeader) break;
    Row row;
    row.kind = Row::Kind::Warning;
    row.mark = Mark::Rain;
    row.label = titleOf(warning.item);
    char when[pim::ui::kDateTextSize];
    pim::ui::formatDate(when, sizeof(when), warning.date, pim::ui::DateStyle::Short,
                        PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames);
    char value[64];
    if (warning.startTime == pim::ItemSummary::kNoTime) {
      std::snprintf(value, sizeof(value), "%u%% %s", warning.chance, when);
    } else {
      std::snprintf(value, sizeof(value), "%u%% %s %s", warning.chance, when, timeText(warning.startTime).c_str());
    }
    row.value = value;
    row.screen = PimNavigation::kScreenEventView;
    row.item = warning.item;
    row.date = warning.occurrence;
    out.push_back(std::move(row));
  }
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

void AgendaScreen::turnDay(const int direction) {
  if (direction < 0 ? !canEarlier : !canLater) return;
  show(pim::addDays(date, direction), 0);
}

const char* AgendaScreen::actionLabel(const uint8_t index) const {
  switch (index) {
    case 0:
      return tr(STR_PIM_EARLIER);
    case 1:
      return tr(STR_PIM_TODAY);
    default:
      return tr(STR_PIM_LATER);
  }
}

bool AgendaScreen::actionEnabled(const uint8_t index) const {
  switch (index) {
    case 0:
      return canEarlier;
    case 1:
      return !onToday;
    default:
      return canLater;
  }
}

void AgendaScreen::onAction(const uint8_t index) {
  if (index == 1) {
    showToday();
    return;
  }
  turnDay(index == 2 ? 1 : -1);
}

bool AgendaScreen::onButtonAction(const pim::ui::ButtonAction action) {
  using pim::ui::ButtonAction;
  switch (action) {
    case ButtonAction::Previous:
    case ButtonAction::Next:
      turnDay(action == ButtonAction::Next ? 1 : -1);
      return true;
    case ButtonAction::JumpToToday:
    case ButtonAction::Today:
      // Already here: back to today's page.
      showToday();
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

  // The timeline's rows: from the first entry (or Earlier) line to the last.
  int firstLine = -1;
  int lastLine = -1;
  for (size_t i = 0; i < rows.size() && i < kMaxRows; ++i) {
    const Row::Kind kind = rows[i].kind;
    if (kind == Row::Kind::Entry || kind == Row::Kind::Earlier || kind == Row::Kind::More) {
      if (firstLine < 0) firstLine = static_cast<int>(i);
      lastLine = static_cast<int>(i);
    }
  }
  if (firstLine < 0) {
    // Only the header: say the day is empty below it.
    const auto y = static_cast<int16_t>(content.y + static_cast<int16_t>(rows.size()) * rowHeight);
    body.align = fui::TextAlign::Center;
    target.text(fui::Rect{content.x, y, content.width, rowHeight}, tr(STR_PIM_NOTHING_ON_DAY), body);
    body.align = fui::TextAlign::Left;
  } else {
    // The thin vertical line through the entries' dots; it runs on past a
    // part's ends, where the day goes on.
    const auto top = static_cast<int16_t>(content.y + firstLine * rowHeight +
                                          (rows[firstLine].kind == Row::Kind::Earlier ? 0 : rowHeight / 2));
    const auto bottom = static_cast<int16_t>(content.y + lastLine * rowHeight +
                                             (rows[lastLine].kind == Row::Kind::More ? rowHeight : rowHeight / 2));
    target.fill(fui::Rect{static_cast<int16_t>(lineX - kLineWidth / 2), top, kLineWidth,
                          static_cast<int16_t>(std::max(bottom - top, 1))},
                ink);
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
      case Row::Kind::Date:
      case Row::Kind::Weather:
      case Row::Kind::Warning: {
        fui::TextStyle style = body;
        style.bold = row.kind == Row::Kind::Date;
        fui::BitmapRef icon{};
        if (row.symbol != pim::ui::WeatherSymbol::None) {
          icon = pim_weather::symbolIcon(row.symbol);
        } else if (row.mark == Mark::Rain) {
          icon = pim_weather::markIcon(pim_weather::WeatherMark::Umbrella);
        }
        pim_rows::drawIconText(target,
                               fui::Rect{left, rect.y, static_cast<int16_t>(right - left - valueWidth), rowHeight},
                               icon, row.label.c_str(), style, kPad);
        break;
      }
      case Row::Kind::Earlier:
      case Row::Kind::More: {
        fui::TextStyle style = small;
        target.text(fui::Rect{textX, rect.y, static_cast<int16_t>(right - textX), rowHeight}, row.label.c_str(), style);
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
    // A rule under the header, above the timeline.
    if (static_cast<int>(i) + 1 == firstLine) {
      target.fill(fui::Rect{left, static_cast<int16_t>(rect.bottom() - 1), static_cast<int16_t>(right - left), 1},
                  fui::Paint::solid(fui::Color::LightGray));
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
  switch (row.kind) {
    case Row::Kind::Earlier:
      if (part > 0) show(date, static_cast<uint8_t>(part - 1));
      return;
    case Row::Kind::More:
      if (part < pim::ui::kMaxAgendaPart) show(date, static_cast<uint8_t>(part + 1));
      return;
    default:
      break;
  }
  if (row.reading) {
    if (row.index >= reading.size()) return;
    const std::string path(reading[row.index].path.c_str());
    app.clearTapFlash();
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
