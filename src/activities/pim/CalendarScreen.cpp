#if CROSSPDA_PIM

#include "CalendarScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimHistory.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>
#include <PimRecurrence.h>
#include <PimTaskEdit.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "PimDeviceTime.h"
#include "PimEditorActivity.h"
#include "PimListIcons.h"
#include "PimNavigation.h"
#include "PimRowText.h"
#include "PimService.h"
#include "PimWeatherShared.h"

namespace fui = freeink::ui;
using pim::ui::CalendarBox;
using pim::ui::CalendarEntry;
using pim::ui::CalendarMode;
using pim::ui::CalendarViewId;

namespace {

enum CalendarAction : uint8_t { kNew, kGoTo, kShow };
constexpr int16_t kValueToday = 0;  // then kValueToday + 1 + the view's id

constexpr uint32_t kNoClockDate = 20260101;  // shown until the clock is set
constexpr int16_t kPad = 4;
constexpr int16_t kMarkSize = 6;
constexpr uint8_t kRuleWidth = 2;
constexpr int16_t kWideRow = 120;  // narrower rows and blocks are in a week column
constexpr int16_t kLabelWidth = pim::ui::CalendarLayoutInput{}.labelWidth;

const fui::BitmapRef kLinkMark = fui::bitmapFromIcon(icon_pim_link_20);

const char* viewLabel(const CalendarViewId id) {
  switch (id) {
    case CalendarViewId::Day:
      return tr(STR_PIM_VIEW_DAY);
    case CalendarViewId::WeekGrid:
      return tr(STR_PIM_VIEW_WEEK);
    case CalendarViewId::WeekBoxes:
      return tr(STR_PIM_VIEW_BOXES);
    case CalendarViewId::Month:
      break;
  }
  return tr(STR_PIM_VIEW_MONTH);
}

fui::Rect toRect(const pim::ui::FrameRect& r) { return fui::Rect{r.x, r.y, r.width, r.height}; }

uint32_t localToday() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  return PIM_SERVICE.localNow(date, seconds) ? date : 0;
}

using pim_rows::clock24h;

}  // namespace

CalendarScreen::CalendarScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint32_t date)
    : PimScreen("PimCalendar", renderer, mappedInput, pim::ui::AppSlot::Calendar), date(date) {}

void CalendarScreen::onEnterScreen() {
  app.on(kViewRowAction, &CalendarScreen::onViewRowEvent, this);
  app.on(kContentAction, &CalendarScreen::onContentEvent, this);
  wantTasks = PIM_SERVICE.settings().calendar.showTasks;
  // The last view used, or the row's first if it has left the row.
  const pim::ui::CalendarSettings& calendar = PIM_SERVICE.settings().calendar;
  const uint8_t last = pim::ui::viewShown(calendar, calendar.lastView) ? calendar.lastView : calendar.views[0];
  const auto shown = static_cast<CalendarViewId>(last);
  uint32_t start = date;
  if (start == 0) start = localToday();
  show(shown, start != 0 ? start : kNoClockDate);
}

const char* CalendarScreen::pickerLabel() const {
  return mode == CalendarMode::Tasks ? tr(STR_PIM_TASKS) : tr(STR_PIM_EVENTS);
}

// Spec "Calendar shows events or tasks": one tap switches, and the Calendar
// reopens in the mode. A failed save still switches; the next save of the
// view tries again.
void CalendarScreen::onNotebookPicker() {
  app.clearTapFlash();
  wantTasks = !wantTasks;
  pim::ui::CalendarSettings calendar = PIM_SERVICE.settings().calendar;
  calendar.showTasks = wantTasks;
  if (!PIM_SERVICE.setCalendar(calendar)) LOG_ERR("PIM", "Calendar mode not saved");
  show(view, date);
}

void CalendarScreen::loadWeather(const uint32_t now) {
  weatherDate = now;
  DayWeather days[kWeatherDays];
  pim::ui::Forecast forecast;  // PSRAM, only while this runs
  if (now != 0 && pim_weather::loadDefaultForecast(forecast)) {
    const pim::ui::TemperatureUnit unit = PIM_SERVICE.settings().weather.temperature;
    for (uint8_t i = 0; i < kWeatherDays; ++i) {
      const uint32_t date = pim::addDays(now, i);
      const pim::ui::WeatherDay* day = pim::ui::weatherDay(forecast, date);
      if (day == nullptr) continue;
      days[i].date = date;
      days[i].symbol = pim::ui::weatherSymbol(day->code);
      pim::ui::formatHighLow(day->high, day->low, unit, days[i].highLow, sizeof(days[i].highLow));
      pim::ui::formatTemperature(day->high, unit, false, days[i].high, sizeof(days[i].high));
    }
  }
  RenderLock lock;
  std::copy(days, days + kWeatherDays, weather);
}

const CalendarScreen::DayWeather* CalendarScreen::weatherFor(const uint32_t date) const {
  for (const DayWeather& day : weather) {
    if (day.date != 0 && day.date == date) return &day;
  }
  return nullptr;
}

bool CalendarScreen::drawWeather(UiScreen& screen, const fui::Rect rect, const uint32_t date,
                                 const bool inverted) const {
  const DayWeather* day = weatherFor(date);
  if (day == nullptr) return false;
  fui::DrawTarget& target = screen.target();
  const fui::BitmapRef icon = pim_weather::symbolIcon(day->symbol);
  fui::TextStyle small = screen.theme().smallText;
  small.align = fui::TextAlign::Center;
  small.color = inverted ? fui::Color::White : fui::Color::Black;
  constexpr int16_t kIconGap = 2;
  // "-12°/-15°" or a °F high may not fit a narrow column: the high alone,
  // then the symbol alone.
  const int16_t room = static_cast<int16_t>(rect.width - (icon ? icon.width + kIconGap : 0));
  const char* text = "";
  if (target.measureText(small.font, day->highLow, small).width <= room) {
    text = day->highLow;
  } else if (target.measureText(small.font, day->high, small).width <= room) {
    text = day->high;
  }
  if (icon && rect.width < static_cast<int16_t>(icon.width)) return true;
  pim_rows::drawIconText(target, rect, icon, text, small, kIconGap);
  return true;
}

void CalendarScreen::show(const CalendarViewId shown, const uint32_t day) {
  const uint32_t now = localToday();
  if (now != weatherDate) loadWeather(now);
  const pim::ui::PimSettings& settings = PIM_SERVICE.settings();
  const pim::ui::CalendarView& calendarView = pim::ui::calendarView(shown);
  const CalendarMode showing = wantTasks ? CalendarMode::Tasks : CalendarMode::Events;
  pim::ui::CalendarDataSource loaded;
  pim::PVector<pim::PString> loadedTitles;
  if (PIM_SERVICE.isOpen()) {
    const pim::PimStore& store = PIM_SERVICE.store();
    const pim_time::DeviceLocalTime device;
    const pim::ui::EventTimes times(device, &pim_time::tableRule);
    loaded.build(store, calendarView.range(day, settings.appearance.firstWeekday), now, showing, times);
    // Month with marks draws no titles: don't copy them.
    const bool needTitles = shown != CalendarViewId::Month || settings.calendar.monthTitles;
    if (needTitles) loadedTitles.resize(loaded.entryCount());
    // Titles are copied here, as the render task can't read the store.
    const pim::ui::DateRange range = loaded.range();
    size_t index = 0;
    for (uint32_t d = range.first; needTitles && d != 0 && d <= range.last; d = pim::addDays(d, 1)) {
      size_t count = 0;
      const CalendarEntry* entries = loaded.entries(d, count);
      for (size_t i = 0; i < count; ++i, ++index) {
        const pim::ItemSummary* summary = store.summary(entries[i].item);
        if (summary == nullptr) continue;
        if (entries[i].kind == CalendarEntry::Kind::Birthday || entries[i].kind == CalendarEntry::Kind::Anniversary) {
          char text[120];
          pim_rows::birthdayText(entries[i].kind == CalendarEntry::Kind::Birthday, summary->title.c_str(), text,
                                 sizeof(text));
          loadedTitles[index] = text;
        } else {
          loadedTitles[index] = summary->title;
        }
      }
    }
  }

  // The title: the day, the week's number or the month.
  char text[pim::ui::kDateTextSize];
  if (shown == CalendarViewId::Day) {
    pim::ui::formatDate(text, sizeof(text), day, pim::ui::DateStyle::Long, settings.appearance.dateOrder,
                        pim::ui::kEnglishDateNames);
  } else if (shown == CalendarViewId::Month) {
    snprintf(text, sizeof(text), "%s %u", pim::ui::kEnglishDateNames.months[day / 100 % 100 - 1],
             static_cast<unsigned>(day / 10000));
  } else {
    snprintf(text, sizeof(text), tr(STR_PIM_WEEK_FORMAT),
             pim::ui::weekNumber(pim::ui::startOfWeek(day, settings.appearance.firstWeekday)));
  }
  const bool viewChanged = shown != view;
  {
    RenderLock lock;
    view = shown;
    mode = showing;
    date = day;
    today = now;
    source.swap(loaded);
    titles.swap(loadedTitles);
    scroll = 0;
    earlierPages.clear();
    snprintf(titleText, sizeof(titleText), "%s", text);
    laidOut = false;
  }
  // Back returns to this day; the Calendar reopens in this view.
  if (!PIM_SERVICE.history().empty()) {
    pim::ui::ScrollAnchor anchor;
    anchor.time = day;
    PIM_SERVICE.history().setAnchor(anchor);
  }
  app.clearTapFlash();
  requestUpdate();
  // Saved when the view changes, so it survives a power-off (one small
  // record each time); a failed save is tried again at the next change.
  if (viewChanged &&
      (settings.calendar.lastView != static_cast<uint8_t>(shown) || settings.calendar.showTasks != wantTasks)) {
    pim::ui::CalendarSettings calendar = settings.calendar;
    calendar.lastView = static_cast<uint8_t>(shown);
    calendar.showTasks = wantTasks;
    if (!PIM_SERVICE.setCalendar(calendar)) LOG_ERR("PIM", "Calendar view not saved");
  }
}

void CalendarScreen::turnPage(const int direction) {
  {
    RenderLock lock;
    if (!laidOut) return;  // the layout isn't for what's shown yet
    if (direction > 0) {
      if (layout.nextScroll == 0) return;
      earlierPages.push_back(scroll);
      scroll = layout.nextScroll;
    } else {
      if (earlierPages.empty()) return;
      scroll = earlierPages.back();
      earlierPages.pop_back();
    }
    laidOut = false;
  }
  app.clearTapFlash();
  requestUpdate();
}

const char* CalendarScreen::actionLabel(const uint8_t index) const {
  switch (index) {
    case kNew:
      return tr(STR_PIM_NEW);
    case kGoTo:
      return tr(STR_PIM_GO_TO);
    default:
      return tr(STR_PIM_SHOW);
  }
}

bool CalendarScreen::actionEnabled(const uint8_t) const { return true; }

void CalendarScreen::onAction(const uint8_t index) {
  if (index == kNew) newMenu();
  if (index == kGoTo) goToDate();
  if (index == kShow) showMenu();
}

void CalendarScreen::saveSettings(pim::ui::CalendarSettings calendar) {
  // Leave the view only if this change took it out of the row; saving
  // `lastView` with it keeps this to one record.
  const pim::ui::CalendarSettings& before = PIM_SERVICE.settings().calendar;
  const auto id = static_cast<uint8_t>(view);
  const bool hidden = pim::ui::viewShown(before, id) && !pim::ui::viewShown(calendar, id);
  const CalendarViewId shown = hidden ? static_cast<CalendarViewId>(calendar.views[0]) : view;
  calendar.lastView = static_cast<uint8_t>(shown);
  if (!PIM_SERVICE.setCalendar(calendar)) {
    LOG_ERR("PIM", "Calendar settings not saved");
    return;
  }
  show(shown, date);  // titles may be needed now
}

// Spec "Calendar action bar": the Day view's hours, titles or marks in
// Month, the view row, and private records (with a PIN set).
void CalendarScreen::showMenu() {
  enum : int { kHours, kMonth, kViews, kPrivate };
  const pim::ui::CalendarSettings& calendar = PIM_SERVICE.settings().calendar;
  char start[pim::ui::kDateTextSize];
  char end[pim::ui::kDateTextSize];
  hourLabel(start, sizeof(start), calendar.dayStartHour);
  hourLabel(end, sizeof(end), calendar.dayEndHour);
  char hours[2 * pim::ui::kDateTextSize + 32];
  snprintf(hours, sizeof(hours), tr(STR_PIM_DAY_HOURS_FORMAT), start, end);
  char month[48];
  snprintf(month, sizeof(month), tr(STR_PIM_MONTH_FORMAT),
           calendar.monthTitles ? tr(STR_PIM_TITLES) : tr(STR_PIM_MARKS));
  char privateRecords[48];
  snprintf(privateRecords, sizeof(privateRecords),
           PIM_SERVICE.privateShown() ? tr(STR_PIM_VIEW_SHOWN_FORMAT) : tr(STR_PIM_VIEW_HIDDEN_FORMAT),
           tr(STR_PIM_PRIVATE));
  const char* options[] = {hours, month, tr(STR_PIM_VIEWS), privateRecords};
  // Private records only with a PIN: with none they are always shown.
  const int count = PIM_SERVICE.pinSet() ? 4 : 3;
  showOptions(tr(STR_PIM_SHOW), options, count, 0, [this](const int choice) {
    if (choice == kHours) chooseHours();
    if (choice == kMonth) {
      const char* kinds[] = {tr(STR_PIM_MARKS), tr(STR_PIM_TITLES)};
      showOptions(tr(STR_PIM_VIEW_MONTH), kinds, 2, PIM_SERVICE.settings().calendar.monthTitles ? 1 : 0,
                  [this](const int kind) {
                    if (kind < 0 || kind > 1) return;
                    pim::ui::CalendarSettings changed = PIM_SERVICE.settings().calendar;
                    changed.monthTitles = kind == 1;
                    saveSettings(changed);
                  });
    }
    if (choice == kViews) chooseViews();
    if (choice == kPrivate) togglePrivate([this]() { show(view, date); });
  });
}

void CalendarScreen::hourLabel(char* out, const size_t size, const uint8_t hour) {
  if (hour >= 24) {
    snprintf(out, size, "%s", tr(STR_PIM_MIDNIGHT));
  } else {
    pim::ui::formatTime(out, size, static_cast<uint16_t>(hour * 60), clock24h(), pim::ui::kEnglishDateNames);
  }
}

// The start hour, then an end hour after it (spec "Day view hours are a user setting").
void CalendarScreen::chooseHours() {
  // Short-lived: the popup copies the labels.
  char labels[24][pim::ui::kDateTextSize];
  const char* options[24];
  for (uint8_t hour = 0; hour < 24; ++hour) {
    hourLabel(labels[hour], sizeof(labels[hour]), hour);
    options[hour] = labels[hour];
  }
  showOptions(tr(STR_PIM_DAY_STARTS), options, 24, PIM_SERVICE.settings().calendar.dayStartHour,
              [this](const int first) {
                if (first < 0 || first > 23) return;
                char ends[24][pim::ui::kDateTextSize];
                const char* endOptions[24];
                const int count = 24 - first;  // first + 1 to 24
                for (int i = 0; i < count; ++i) {
                  hourLabel(ends[i], sizeof(ends[i]), static_cast<uint8_t>(first + 1 + i));
                  endOptions[i] = ends[i];
                }
                const int endNow = PIM_SERVICE.settings().calendar.dayEndHour;
                const int current = endNow > first ? endNow - first - 1 : count - 1;
                showOptions(tr(STR_PIM_DAY_ENDS), endOptions, count, current, [this, first](const int last) {
                  if (last < 0 || last >= 24 - first) return;
                  pim::ui::CalendarSettings changed = PIM_SERVICE.settings().calendar;
                  changed.dayStartHour = static_cast<uint8_t>(first);
                  changed.dayEndHour = static_cast<uint8_t>(first + 1 + last);
                  saveSettings(changed);
                });
              });
}

// Every view, the row's first (owner, 2026-12-09); a chosen view offers
// only what it can do (Hide, Show, Move left, Move right), then the list
// shows again. Back from that choice also returns to the list.
void CalendarScreen::chooseViews() {
  using pim::ui::CalendarSettings;
  const CalendarSettings& calendar = PIM_SERVICE.settings().calendar;
  uint8_t listed[CalendarSettings::kViews];
  std::copy(calendar.views, calendar.views + CalendarSettings::kViews, listed);
  char labels[CalendarSettings::kViews][48];
  const char* options[CalendarSettings::kViews];
  for (uint8_t i = 0; i < CalendarSettings::kViews; ++i) {
    snprintf(labels[i], sizeof(labels[i]),
             i < calendar.viewCount ? tr(STR_PIM_VIEW_SHOWN_FORMAT) : tr(STR_PIM_VIEW_HIDDEN_FORMAT),
             viewLabel(static_cast<CalendarViewId>(listed[i])));
    options[i] = labels[i];
  }
  showOptions(tr(STR_PIM_VIEWS), options, CalendarSettings::kViews, 0, [this, listed](const int choice) {
    if (choice < 0 || choice >= CalendarSettings::kViews) return;
    const uint8_t picked = listed[choice];
    enum Act : uint8_t { kToggle, kLeft, kRight };
    const CalendarSettings& now = PIM_SERVICE.settings().calendar;
    const bool shown = choice < now.viewCount;
    Act acts[3];
    const char* labels[3];
    int count = 0;
    if (!shown || now.viewCount > 1) {
      acts[count] = kToggle;
      labels[count++] = shown ? tr(STR_HIDE) : tr(STR_SHOW);
    }
    if (shown && choice > 0) {
      acts[count] = kLeft;
      labels[count++] = tr(STR_PIM_MOVE_LEFT);
    }
    if (shown && choice + 1 < now.viewCount) {
      acts[count] = kRight;
      labels[count++] = tr(STR_PIM_MOVE_RIGHT);
    }
    if (count == 0) {  // the only view: nothing to do
      chooseViews();
      return;
    }
    showOptions(viewLabel(static_cast<CalendarViewId>(picked)), labels, count, 0,
                [this, picked, shown, acts, count](const int action) {
                  if (action >= 0 && action < count) {
                    CalendarSettings changed = PIM_SERVICE.settings().calendar;
                    const bool done = acts[action] == kToggle
                                          ? pim::ui::showView(changed, picked, !shown)
                                          : pim::ui::moveView(changed, picked, acts[action] == kLeft ? -1 : 1);
                    if (done) saveSettings(changed);
                  }
                  chooseViews();
                });
  });
}

// Spec "New in the Calendar": on the shown day, in the default notebook (the
// Calendar has no notebook choice); events or tasks by the mode.
void CalendarScreen::newMenu() {
  if (!PIM_SERVICE.isOpen()) return;
  const bool tasks = mode == CalendarMode::Tasks;
  // The usual choices, then the event templates (spec "New from a template";
  // a task template's copy has no due date, so it wouldn't show here).
  pim::PVector<pim::RecordId> templates;
  if (!tasks) templates = offeredTemplates(pim::kRoleEvent);
  const size_t fixed = tasks ? 2 : 1;
  const char* options[2 + kMaxTemplates] = {};
  if (tasks) {
    options[0] = tr(STR_PIM_TODO);
    options[1] = tr(STR_PIM_FLOATING_TODO);
  } else {
    options[0] = tr(STR_PIM_APPOINTMENT);
  }
  templateLabels(templates, options + fixed);
  showOptions(tr(STR_PIM_NEW), options, static_cast<int>(fixed + templates.size()), 0,
              [this, tasks, fixed, templates = std::move(templates)](const int choice) {
                if (!PIM_SERVICE.isOpen() || choice < 0) return;
                const pim::RecordId into = pim::ui::newItemNotebook(pim::RecordId{}, PIM_SERVICE.store());
                const auto index = static_cast<size_t>(choice);
                if (index >= fixed) {
                  if (index - fixed < templates.size()) {
                    useTemplate(templates[index - fixed], pim::kRoleEvent, {into, pim::RecordId{}, date});
                  }
                } else if (tasks) {
                  newTodo(into, index == 1);
                } else {
                  newAppointment(date, into);
                }
              });
}

void CalendarScreen::newTodo(const pim::RecordId& notebook, const bool floating) {
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_NEW_TASK), "",
                                                       PimEditorActivity::Mode::Title, pim::ui::kTitleEditMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: new to-do keyboard");
    return;
  }
  app.clearTapFlash();
  const uint32_t due = date;
  startActivityForResult(std::move(keyboard), [this, notebook, floating, due](const ActivityResult& result) {
    if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::Item task;
    task.roles = pim::kRoleTask;
    task.notebook = notebook;
    task.dueDate = due;
    task.floating = floating;
    if (!pim::ui::titleFromTyping(text.c_str(), text.size(), task.title)) return;
    pim::PimStore& store = PIM_SERVICE.store();
    if (!store.createItem(task)) {
      LOG_ERR("PIM", "Task not created: %u", static_cast<unsigned>(store.lastError()));
      return;
    }
    show(view, date);  // it is listed on its day
  });
}

void CalendarScreen::goToDate() {
  typeDate(tr(STR_PIM_GO_TO_DATE), date, [this](const uint32_t picked) { show(view, picked); });
}

bool CalendarScreen::onButtonAction(const pim::ui::ButtonAction action) {
  switch (action) {
    case pim::ui::ButtonAction::Previous:
    case pim::ui::ButtonAction::Next:
      show(view, pim::ui::calendarView(view).step(date, action == pim::ui::ButtonAction::Next ? 1 : -1));
      return true;
    case pim::ui::ButtonAction::JumpToToday: {
      const uint32_t now = localToday();
      if (now != 0) show(view, now);
      return true;
    }
    default:
      return false;
  }
}

bool CalendarScreen::onSideHold(const bool right) {
  turnPage(right ? 1 : -1);
  return true;  // the hold pages here, whatever it's mapped to (owner, 2026-12-09)
}

void CalendarScreen::onViewRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<CalendarScreen*>(user);
  if (event.value == kValueToday) {
    const uint32_t now = localToday();
    if (now != 0) self->show(self->view, now);
    return;
  }
  const int id = event.value - kValueToday - 1;
  if (id >= 0 && id < pim::ui::CalendarSettings::kViews) self->show(static_cast<CalendarViewId>(id), self->date);
}

void CalendarScreen::onContentEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<CalendarScreen*>(user);
  int x = 0;
  int y = 0;
  if (!self->mappedInput.wasScreenTapped(x, y)) return;  // the tap being routed
  CalendarBox box;
  {
    RenderLock lock;
    if (!self->laidOut) return;
    const CalendarBox* hit = pim::ui::calendarHit(self->layout, static_cast<int16_t>(x), static_cast<int16_t>(y));
    if (hit == nullptr) return;
    box = *hit;
  }
  self->onBox(box);
}

void CalendarScreen::onBox(const CalendarBox& box) {
  switch (box.kind) {
    case CalendarBox::Kind::DayHeader:
    case CalendarBox::Kind::DayBox:
    case CalendarBox::Kind::MoreRow:
      show(CalendarViewId::Day, box.date);
      return;
    case CalendarBox::Kind::PageUp:
      turnPage(-1);
      return;
    case CalendarBox::Kind::PageDown:
      turnPage(1);
      return;
    case CalendarBox::Kind::EntryRow:
    case CalendarBox::Kind::EventBlock: {
      CalendarEntry entry;
      {
        RenderLock lock;
        size_t count = 0;
        const CalendarEntry* entries = source.entries(box.date, count);
        if (entries == nullptr || box.entry >= count) return;
        entry = entries[box.entry];
      }
      if (entry.kind == CalendarEntry::Kind::Task) {
        app.clearTapFlash();
        PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenTaskView, pim::ui::AppSlot::Calendar,
                                entry.item);
      } else if (entry.kind == CalendarEntry::Kind::Event) {
        app.clearTapFlash();
        PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenEventView, pim::ui::AppSlot::Calendar,
                                entry.item, entry.occurrence);
      } else {  // a birthday or anniversary: its contact
        app.clearTapFlash();
        PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenContactView, pim::ui::AppSlot::Calendar,
                                entry.item);
      }
      return;
    }
    case CalendarBox::Kind::HourLine:
      // Spec "Tap an empty hour".
      if (PIM_SERVICE.isOpen()) {
        newAppointment(box.date, pim::ui::newItemNotebook(pim::RecordId{}, PIM_SERVICE.store()), box.minutes);
      }
      return;
    default:
      return;
  }
}

const CalendarEntry* CalendarScreen::entryOf(const CalendarBox& box, const pim::PString** title) const {
  size_t count = 0;
  const CalendarEntry* entries = source.entries(box.date, count);
  if (entries == nullptr || box.entry >= count) return nullptr;
  const size_t index = source.firstOf(box.date) + box.entry;
  *title = index < titles.size() ? &titles[index] : nullptr;
  return &entries[box.entry];
}

void CalendarScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();
  const pim::ui::PimSettings& settings = PIM_SERVICE.settings();

  // The view row: Today, then a button per view; the current one inverted.
  const fui::Rect row{content.x, static_cast<int16_t>(content.bottom() - pim::ui::kMinTouchSize), content.width,
                      pim::ui::kMinTouchSize};
  fui::StyleSet rowStyles;
  rowStyles.explicitlySet = true;
  rowStyles.selected.background = fui::Paint::solid(fui::Color::Black);
  rowStyles.selected.foreground = fui::Paint::solid(fui::Color::White);
  rowStyles.active = rowStyles.selected;
  const pim::ui::CalendarSettings& calendar = settings.calendar;
  const auto buttons = static_cast<int>(calendar.viewCount + 1);
  for (int i = 0; i < buttons; ++i) {
    const auto rowView = static_cast<CalendarViewId>(i > 0 ? calendar.views[i - 1] : 0);
    fui::ButtonProps button;
    button.label = i == 0 ? tr(STR_PIM_TODAY) : viewLabel(rowView);
    button.action = kViewRowAction;
    // The view's id, not its place, so a tap can't pick a view the row just moved.
    button.value = static_cast<int16_t>(i == 0 ? kValueToday : kValueToday + 1 + static_cast<int>(rowView));
    button.state = i > 0 && rowView == view ? fui::StateSelected : fui::StateNormal;
    button.styles = rowStyles;
    button.borderEdges = fui::EdgesNone;
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.text.font = theme.fontBody;
    button.text.align = fui::TextAlign::Center;
    const auto x = static_cast<int16_t>(row.x + row.width * i / buttons);
    const auto right = static_cast<int16_t>(row.x + row.width * (i + 1) / buttons);
    screen.button(button, fui::Rect{x, static_cast<int16_t>(row.y + kRuleWidth), static_cast<int16_t>(right - x),
                                    static_cast<int16_t>(row.height - kRuleWidth)});
  }
  target.fill(fui::Rect{row.x, row.y, row.width, kRuleWidth}, fui::Paint::solid(fui::Color::Black));

  // The view, laid out for this screen and page.
  pim::ui::CalendarLayoutInput in;
  in.area = {content.x, content.y, content.width, static_cast<int16_t>(row.y - content.y)};
  in.date = date;
  in.today = today;
  in.firstWeekday = settings.appearance.firstWeekday;
  in.source = &source;
  in.dayStartHour = settings.calendar.dayStartHour;
  in.dayEndHour = settings.calendar.dayEndHour;
  in.monthTitles = settings.calendar.monthTitles;
  in.hours = mode == CalendarMode::Events;
  in.scroll = scroll;
  pim::ui::calendarView(view).layout(in, layout);
  layoutLeft = in.area.x;
  laidOut = true;  // taps may use `layout` now
  // One tap area for the whole view; onContentEvent() finds the box.
  screen.frame().hit(toRect(in.area), kContentAction, 0, fui::InputTouch);
  for (const CalendarBox& box : layout.boxes) drawBox(screen, box);
}

void CalendarScreen::drawBox(UiScreen& screen, const CalendarBox& box) const {
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Rect rect = toRect(box.rect);
  fui::TextStyle small = theme.smallText;
  fui::TextStyle body = theme.bodyText;
  const int16_t smallHeight = target.lineHeight(small.font);
  const auto smallY = static_cast<int16_t>(rect.y + (rect.height - smallHeight) / 2);
  const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
  const pim::ui::DateNames& names = pim::ui::kEnglishDateNames;
  const int day = static_cast<int>(box.date % 100);
  const char* weekday = box.date != 0 ? names.weekdays[pim::weekdayOf(box.date)] : "";
  char text[pim::ui::kDateTextSize + 16];

  switch (box.kind) {
    case CalendarBox::Kind::DayHeader: {
      // The weekday over the day's number; the shown day inverted, today ringed.
      if (box.selected) target.fill(rect, ink);
      if (box.today) target.stroke(rect.inset(fui::Insets{2, 2, 2, 2}), ink, 2);
      small.align = fui::TextAlign::Center;
      small.color = box.selected ? fui::Color::White : fui::Color::Black;
      const auto half = static_cast<int16_t>(rect.height / 2);
      // With weather: "Mon 7" over its symbol and high/low.
      const fui::Rect lower{static_cast<int16_t>(rect.x + 3), static_cast<int16_t>(rect.y + half),
                            static_cast<int16_t>(rect.width - 6), static_cast<int16_t>(rect.height - half - 2)};
      if (drawWeather(screen, lower, box.date, box.selected)) {
        // A narrow column keeps the day's number rather than a cut "Sat …".
        small.bold = true;
        snprintf(text, sizeof(text), "%s %d", weekday, day);
        if (target.measureText(small.font, text, small).width > rect.width - 4) snprintf(text, sizeof(text), "%d", day);
        target.text(fui::Rect{rect.x, rect.y, rect.width, half}, text, small);
        return;
      }
      target.text(fui::Rect{rect.x, rect.y, rect.width, half}, weekday, small);
      snprintf(text, sizeof(text), "%d", day);
      small.bold = true;
      target.text(fui::Rect{rect.x, static_cast<int16_t>(rect.y + half), rect.width, half}, text, small);
      return;
    }
    case CalendarBox::Kind::HourLine: {
      target.fill(fui::Rect{rect.x, rect.y, rect.width, 1}, fui::Paint::solid(fui::Color::LightGray));
      if (!box.label) return;
      pim::ui::formatTime(text, sizeof(text), box.minutes, clock24h(), names);
      // In the label strip at the area's left.
      target.text(fui::Rect{static_cast<int16_t>(layoutLeft + kPad), static_cast<int16_t>(rect.y + kPad),
                            static_cast<int16_t>(kLabelWidth - 2 * kPad), smallHeight},
                  text, small);
      return;
    }
    case CalendarBox::Kind::EntryRow:
    case CalendarBox::Kind::EventBlock:
    case CalendarBox::Kind::Line: {
      if (box.kind == CalendarBox::Kind::Line && box.more > 0) {
        snprintf(text, sizeof(text), tr(STR_PIM_MORE_FORMAT), static_cast<unsigned>(box.more));
        target.text(rect.inset(fui::Insets{0, kPad, 0, kPad}), text, small);
        return;
      }
      const pim::PString* title = nullptr;
      const CalendarEntry* entry = entryOf(box, &title);
      if (entry == nullptr) return;
      const char* name = title && !title->empty() ? title->c_str() : tr(STR_PIM_UNTITLED);
      if (box.kind == CalendarBox::Kind::EventBlock) {
        target.fill(rect, fui::Paint::solid(fui::Color::White));
        target.stroke(rect, ink, box.cut ? 1 : 2);
        const fui::Rect inner = rect.inset(fui::Insets{kPad, kPad, kPad, kPad});
        // The time and title, wrapped to the block; a narrow block (a week
        // column) has no room for the time. "+N" counts the events the lanes
        // couldn't hold.
        text[0] = '\0';
        if (rect.width >= kWideRow) pim::ui::formatTime(text, sizeof(text), entry->startTime, clock24h(), names);
        char line[160];
        if (box.more > 0) {
          snprintf(line, sizeof(line), "+%u %s%s%s", static_cast<unsigned>(box.more), text, text[0] ? " " : "", name);
        } else {
          snprintf(line, sizeof(line), "%s%s%s", text, text[0] ? " " : "", name);
        }
        small.maxLines = static_cast<uint8_t>(std::max(1, inner.height / std::max<int16_t>(smallHeight, 1)));
        target.text(inner, line, small);
        return;
      }
      int16_t x = static_cast<int16_t>(rect.x + kPad);
      int16_t right = static_cast<int16_t>(rect.right() - kPad);
      const bool isLine = box.kind == CalendarBox::Kind::Line;
      // Lines, and rows in a narrow week column, have only the tick box and title.
      const bool compact = isLine || rect.width < kWideRow;
      const fui::TextStyle& style = compact ? small : body;
      const int16_t lineHeight = target.lineHeight(style.font);
      const auto textY = static_cast<int16_t>(rect.y + (rect.height - lineHeight) / 2);
      if (entry->kind == CalendarEntry::Kind::Task) {
        // A small tick box, ticked when done.
        const int16_t size = compact ? 10 : 16;
        const fui::Rect tick{x, static_cast<int16_t>(rect.y + (rect.height - size) / 2), size, size};
        target.stroke(tick, ink, compact ? 1 : 2);
        if (entry->done) target.fill(tick.inset(fui::Insets{3, 3, 3, 3}), ink);
        x = static_cast<int16_t>(x + size + kPad);
      }
      if (!compact) {
        if (entry->carried) {
          // Spec "Overdue tasks on today": marked with its own date.
          pim::ui::formatDate(text, sizeof(text), entry->date, pim::ui::DateStyle::Short, order, names);
          const int16_t width = target.measureText(small.font, text, small).width;
          if (right - width > x) {
            right = static_cast<int16_t>(right - width);
            target.text(fui::Rect{right, smallY, width, smallHeight}, text, small);
            right = static_cast<int16_t>(right - kPad * 2);
          }
        }
        if (entry->marked) {
          right = static_cast<int16_t>(right - kLinkMark.width);
          target.bitmap(fui::Rect{right, static_cast<int16_t>(rect.y + (rect.height - kLinkMark.height) / 2),
                                  static_cast<int16_t>(kLinkMark.width), static_cast<int16_t>(kLinkMark.height)},
                        kLinkMark, fui::BitmapMode::Center);
          right = static_cast<int16_t>(right - kPad);
        }
      } else if (entry->carried || (isLine && entry->timed() && view == CalendarViewId::WeekBoxes)) {
        // Before the title: a carried task's due date (spec "Overdue tasks
        // on today"; only its day number in a Week grid column or a Month
        // day), or in Week boxes the time (Month shows no times).
        if (entry->carried && view == CalendarViewId::WeekBoxes) {
          pim::ui::formatDate(text, sizeof(text), entry->date, pim::ui::DateStyle::Short, order, names);
        } else if (entry->carried) {
          snprintf(text, sizeof(text), "%u", static_cast<unsigned>(entry->date % 100));
        } else {
          pim::ui::formatTime(text, sizeof(text), entry->startTime, clock24h(), names);
        }
        const int16_t width = target.measureText(small.font, text, small).width;
        target.text(fui::Rect{x, textY, width, lineHeight}, text, small);
        x = static_cast<int16_t>(x + width + kPad);
      }
      if (right <= x) return;
      target.text(fui::Rect{x, textY, static_cast<int16_t>(right - x), lineHeight}, name, style);
      if (!isLine) {
        target.fill(fui::Rect{rect.x, static_cast<int16_t>(rect.bottom() - 1), rect.width, 1},
                    fui::Paint::solid(fui::Color::LightGray));
      }
      if (entry->kind == CalendarEntry::Kind::Task && entry->done) {
        // Done tasks are struck through.
        const int16_t width =
            std::min<int16_t>(target.measureText(style.font, name, style).width, static_cast<int16_t>(right - x));
        target.fill(fui::Rect{x, static_cast<int16_t>(textY + lineHeight / 2), width, 1}, ink);
      }
      return;
    }
    case CalendarBox::Kind::MoreRow:
      if (rect.width < kWideRow) {
        snprintf(text, sizeof(text), "+%u", static_cast<unsigned>(box.more));  // a week column
      } else {
        snprintf(text, sizeof(text), tr(STR_PIM_MORE_FORMAT), static_cast<unsigned>(box.more));
      }
      target.text(rect.inset(fui::Insets{0, kPad, 0, kPad}), text, small);
      return;
    case CalendarBox::Kind::DayBox: {
      target.stroke(rect, fui::Paint::solid(fui::Color::LightGray), 1);
      if (box.selected) target.stroke(rect.inset(fui::Insets{1, 1, 1, 1}), ink, 2);
      // The date in the first line: "Mon 7" in Week boxes, the number in Month.
      const bool month = view == CalendarViewId::Month;
      if (month) {
        snprintf(text, sizeof(text), "%d", day);
      } else {
        snprintf(text, sizeof(text), "%s %d", weekday, day);
      }
      const int16_t width = static_cast<int16_t>(target.measureText(small.font, text, small).width + 2 * kPad);
      const fui::Rect date{
          static_cast<int16_t>(rect.x + 2), static_cast<int16_t>(rect.y + 2),
          std::min<int16_t>(width, static_cast<int16_t>(rect.width - 4)),
          std::min<int16_t>(static_cast<int16_t>(smallHeight + 2), static_cast<int16_t>(rect.height - 4))};
      small.bold = true;
      if (box.today) {
        target.fill(date, ink);
        small.color = fui::Color::White;
      }
      small.align = fui::TextAlign::Center;
      target.text(date, text, small);
      // After the date: "+N" at the right, and in Week boxes the day's
      // weather between the two, shrunk to fit.
      auto right = static_cast<int16_t>(rect.right() - kPad);
      if (box.more > 0 && right > date.right()) {
        snprintf(text, sizeof(text), "+%u", static_cast<unsigned>(box.more));
        fui::TextStyle plus = theme.smallText;
        plus.align = fui::TextAlign::Right;
        const auto plusWidth =
            static_cast<int16_t>(std::min<int>(target.measureText(plus.font, text, plus).width, right - date.right()));
        target.text(fui::Rect{static_cast<int16_t>(right - plusWidth), date.y, plusWidth, date.height}, text, plus);
        right = static_cast<int16_t>(right - plusWidth - kPad);
      }
      const auto weatherX = static_cast<int16_t>(date.right() + kPad);
      if (!month && right > weatherX) {
        drawWeather(screen, fui::Rect{weatherX, date.y, static_cast<int16_t>(right - weatherX), date.height}, box.date,
                    false);
      }
      if (box.outside) greyOut(rect.inset(fui::Insets{1, 1, 1, 1}));
      return;
    }
    case CalendarBox::Kind::WeekNumber: {
      const int week = pim::ui::weekNumber(box.date);
      snprintf(text, sizeof(text), tr(STR_PIM_WEEK_FORMAT), week);
      if (target.measureText(small.font, text, small).width > rect.width - 2 * kPad) {
        snprintf(text, sizeof(text), "%d", week);
      }
      small.align = fui::TextAlign::Center;
      target.text(fui::Rect{rect.x, smallY, rect.width, smallHeight}, text, small);
      return;
    }
    case CalendarBox::Kind::WeekdayName:
      small.align = fui::TextAlign::Center;
      if (box.entry >= 1 && box.entry <= 7) {
        target.text(fui::Rect{rect.x, smallY, rect.width, smallHeight}, names.weekdays[box.entry - 1], small);
      }
      return;
    case CalendarBox::Kind::Marks: {
      // A square per entry along the bottom, as many as fit.
      const int fit = std::max(0, (rect.width - kPad) / (kMarkSize + kPad));
      const int shown = std::min<int>(box.more, fit);
      const auto y = static_cast<int16_t>(rect.bottom() - kMarkSize - kPad);
      for (int i = 0; i < shown; ++i) {
        target.fill(fui::Rect{static_cast<int16_t>(rect.x + kPad + i * (kMarkSize + kPad)), y, kMarkSize, kMarkSize},
                    ink);
      }
      return;
    }
    case CalendarBox::Kind::PageUp:
    case CalendarBox::Kind::PageDown: {
      const bool up = box.kind == CalendarBox::Kind::PageUp;
      target.fill(fui::Rect{rect.x, up ? static_cast<int16_t>(rect.bottom() - 1) : rect.y, rect.width, 1}, ink);
      body.align = fui::TextAlign::Center;
      const char* label = up ? tr(STR_PIM_EARLIER) : tr(STR_PIM_LATER);
      const int16_t width = target.measureText(body.font, label, body).width;
      const auto cx = static_cast<int16_t>(rect.x + (rect.width - width) / 2 - 20);
      const auto cy = static_cast<int16_t>(rect.y + rect.height / 2);
      if (up) {
        target.triangle({cx, static_cast<int16_t>(cy - 6)},
                        {static_cast<int16_t>(cx - 7), static_cast<int16_t>(cy + 5)},
                        {static_cast<int16_t>(cx + 7), static_cast<int16_t>(cy + 5)}, ink);
      } else {
        target.triangle({cx, static_cast<int16_t>(cy + 6)},
                        {static_cast<int16_t>(cx - 7), static_cast<int16_t>(cy - 5)},
                        {static_cast<int16_t>(cx + 7), static_cast<int16_t>(cy - 5)}, ink);
      }
      target.text(rect, label, body);
      return;
    }
  }
}

#endif  // CROSSPDA_PIM
