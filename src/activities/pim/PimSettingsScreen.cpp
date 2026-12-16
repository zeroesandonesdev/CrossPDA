#if CROSSPDA_PIM

#include "PimSettingsScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimAgenda.h>
#include <PimButtons.h>
#include <PimCategories.h>
#include <PimDateFormat.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>

#include "NotebookPickerScreen.h"
#include "PimEditorActivity.h"
#include "PimNavigation.h"
#include "PimRowText.h"
#include "PimService.h"

namespace fui = freeink::ui;
using pim::ui::SettingRow;

namespace {

constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;
constexpr uint32_t kSampleDate = 20251206;  // Saturday 6 December 2025, as in the spec
constexpr size_t kMaxWordLists = 8;

const char* labelOf(const SettingRow row) {
  switch (row) {
    case SettingRow::Density:
      return tr(STR_PIM_ROW_SIZE);
    case SettingRow::FullRefresh:
      return tr(STR_PIM_FULL_REFRESH);
    case SettingRow::RefreshEvery:
      return tr(STR_PIM_REFRESH_AFTER);
    case SettingRow::FirstWeekday:
      return tr(STR_PIM_FIRST_DAY);
    case SettingRow::DateOrder:
      return tr(STR_PIM_DATE_ORDER);
    case SettingRow::Buttons:
      return tr(STR_PIM_ORGANISER_BUTTONS);
    case SettingRow::Typing:
      return tr(STR_PIM_TYPING);
    case SettingRow::WordList:
      return tr(STR_PIM_WORD_LIST);
    case SettingRow::AutoCapitalise:
      return tr(STR_PIM_AUTO_CAPITALISE);
    case SettingRow::DoubleSpaceStop:
      return tr(STR_PIM_DOUBLE_SPACE_STOP);
    case SettingRow::LearnedWords:
      return tr(STR_PIM_LEARNED_WORDS);
    case SettingRow::HomeTap:
      return tr(STR_PIM_HOME_TAP);
    case SettingRow::HomeHold:
      return tr(STR_PIM_HOME_HOLD);
    case SettingRow::LeftTap:
      return tr(STR_PIM_LEFT_TAP);
    case SettingRow::LeftHold:
      return tr(STR_PIM_LEFT_HOLD);
    case SettingRow::RightTap:
      return tr(STR_PIM_RIGHT_TAP);
    case SettingRow::RightHold:
      return tr(STR_PIM_RIGHT_HOLD);
    case SettingRow::Today:
      return tr(STR_PIM_TODAY);
    case SettingRow::TodayWidgets:
      return tr(STR_PIM_WIDGETS);
    case SettingRow::TodayTimeline:
      return tr(STR_PIM_TIMELINE);
    case SettingRow::WidgetDate:
    case SettingRow::WidgetReading:
    case SettingRow::WidgetSchedule:
    case SettingRow::WidgetDueTasks:
    case SettingRow::WidgetRecentNotes:
    case SettingRow::WidgetPinnedNotebooks:
    case SettingRow::WidgetBirthdays:
    case SettingRow::WidgetQuickNote:
    case SettingRow::WidgetWeather:
      return pim_rows::widgetName(pim::ui::widgetOfRow(row));
    case SettingRow::ShowPastEvents:
      return tr(STR_PIM_PAST_EVENTS);
    case SettingRow::ShowCompletedTasks:
      return tr(STR_PIM_COMPLETED_TASKS);
    case SettingRow::ShowNotes:
      return tr(STR_PIM_EDITED_NOTES);
    case SettingRow::ShowFutureEvents:
      return tr(STR_PIM_FUTURE_EVENTS);
    case SettingRow::ShowDueTasks:
      return tr(STR_PIM_DUE_TASKS);
    case SettingRow::ShowBirthdays:
      return tr(STR_PIM_BIRTHDAYS);
    case SettingRow::TimelineNotebooks:
      return tr(STR_PIM_NOTEBOOKS);
    case SettingRow::DaysBack:
      return tr(STR_PIM_DAYS_BACK);
    case SettingRow::DaysAhead:
      return tr(STR_PIM_DAYS_AHEAD);
    case SettingRow::Weather:
    case SettingRow::ShowWeather:
    case SettingRow::WeatherSource:
      return tr(STR_PIM_WEATHER);
    case SettingRow::Security:
      return tr(STR_PIM_SECURITY);
    case SettingRow::Pin:
      return tr(STR_PIM_PIN);
    case SettingRow::PrivateRecords:
      return tr(STR_PIM_PRIVATE);
    case SettingRow::WakeLock:
      return tr(STR_PIM_LOCK_ON_WAKE);
    case SettingRow::OwnerInfo:
      return tr(STR_PIM_OWNER_INFO);
    case SettingRow::SdNote:
      return tr(STR_PIM_SD_NOT_ENCRYPTED);
    case SettingRow::HighlightNotes:
      return tr(STR_PIM_HIGHLIGHTS_TO_NOTES);
    case SettingRow::HighlightNotebook:
      return tr(STR_PIM_HIGHLIGHTS_NOTEBOOK);
    case SettingRow::ReadingBarPosition:
      return tr(STR_PIM_STATUS_BAR_POSITION);
    case SettingRow::WeatherPlaces: {
      // The default place, or Search... when none is saved.
      const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
      if (weather.places.empty()) return tr(STR_PIM_SEARCH_DOTS);
      return weather.places[weather.defaultPlace < weather.places.size() ? weather.defaultPlace : 0].name.c_str();
    }
    // Labels from existing strings and unit symbols (flash budget).
    case SettingRow::WeatherStale:
      return tr(STR_REFRESH_FREQ);
    case SettingRow::WeatherWarn:
      return tr(STR_PIM_RAIN_WARNINGS);
    case SettingRow::WeatherWet:
      return tr(STR_PIM_WET_HOUR);
    case SettingRow::WeatherTemperature:
      return "\xC2\xB0"
             "C / \xC2\xB0"
             "F";
    case SettingRow::WeatherWind:
      return "mph / km/h / m/s";
    case SettingRow::Calendar:
      return tr(STR_PIM_CALENDAR);
    case SettingRow::CalendarDayStarts:
      return tr(STR_PIM_DAY_STARTS);
    case SettingRow::CalendarDayEnds:
      return tr(STR_PIM_DAY_ENDS);
    case SettingRow::CalendarMonth:
      return tr(STR_PIM_VIEW_MONTH);
    case SettingRow::CalendarViews:
      return tr(STR_PIM_VIEWS);
    case SettingRow::CalendarViewDay:
    case SettingRow::CalendarViewWeek:
    case SettingRow::CalendarViewBoxes:
    case SettingRow::CalendarViewMonth:
      return pim_rows::calendarViewName(static_cast<pim::ui::CalendarViewId>(pim::ui::viewOfRow(row)));
    case SettingRow::AgendaCategories:
      return tr(STR_PIM_CATEGORIES);
    case SettingRow::CategoriesTasks:
      return tr(STR_PIM_TASKS);
    case SettingRow::CategoriesEvents:
      return tr(STR_PIM_EVENTS);
    case SettingRow::CategoriesNotes:
      return tr(STR_PIM_NOTES);
    case SettingRow::CategoriesContacts:
      return tr(STR_PIM_CONTACTS);
  }
  return "";
}

// An hour of the day, 0-24: its time in the user's clock, or Midnight for 24.
const char* hourLabel(const uint8_t hour, char (&buffer)[PimSettingsScreen::kChoiceTextSize]) {
  if (hour >= 24) return tr(STR_PIM_MIDNIGHT);
  pim::ui::formatTime(buffer, sizeof(buffer), static_cast<uint16_t>(hour * 60), pim_rows::clock24h(),
                      pim::ui::kEnglishDateNames);
  return buffer;
}

bool weatherOff() { return PIM_SERVICE.settings().weather.source == pim::ui::WeatherSource::Off; }

// The schedule widget's choices, in days: today, or a week.
constexpr uint8_t kScheduleDayChoices[] = {1, 7};

// Indexed by pim::ui::ButtonAction.
const char* actionLabel(const uint8_t action) {
  switch (static_cast<pim::ui::ButtonAction>(action)) {
    case pim::ui::ButtonAction::None:
      return tr(STR_NONE_OPT);
    case pim::ui::ButtonAction::Today:
      return tr(STR_PIM_TODAY);
    case pim::ui::ButtonAction::Launcher:
      return tr(STR_PIM_LAUNCHER);
    case pim::ui::ButtonAction::Calendar:
      return tr(STR_PIM_CALENDAR);
    case pim::ui::ButtonAction::Contacts:
      return tr(STR_PIM_CONTACTS);
    case pim::ui::ButtonAction::Tasks:
      return tr(STR_PIM_TASKS);
    case pim::ui::ButtonAction::Notes:
      return tr(STR_PIM_NOTES);
    case pim::ui::ButtonAction::QuickNote:
      return tr(STR_PIM_QUICK_NOTE);
    case pim::ui::ButtonAction::ContinueReading:
      return tr(STR_PIM_CONTINUE_READING);
    case pim::ui::ButtonAction::Library:
      return tr(STR_LIBRARY);
    case pim::ui::ButtonAction::Previous:
      return tr(STR_PIM_PREVIOUS);
    case pim::ui::ButtonAction::Next:
      return tr(STR_PIM_NEXT);
    case pim::ui::ButtonAction::JumpToToday:
      return tr(STR_PIM_JUMP_TO_TODAY);
    case pim::ui::ButtonAction::Search:
      return tr(STR_SEARCH);
    case pim::ui::ButtonAction::Sync:
      return tr(STR_PIM_SYNC);
  }
  return "";
}

// A word list's name: the two English lists by name, others as their file.
const char* wordListLabel(const pim::PString& name) {
  if (name == "en-GB") return tr(STR_PIM_ENGLISH_UK);
  if (name == "en-US") return tr(STR_PIM_ENGLISH_US);
  return name.c_str();
}

// The text of choice `index` of `row`, in `buffer` when it has to be built.
const char* choiceText(const SettingRow row, const uint8_t index, char (&buffer)[PimSettingsScreen::kChoiceTextSize]) {
  if (row >= SettingRow::HomeTap && row <= SettingRow::RightHold) return actionLabel(index);
  switch (row) {
    case SettingRow::AutoCapitalise:
    case SettingRow::DoubleSpaceStop:
    case SettingRow::ShowPastEvents:
    case SettingRow::ShowCompletedTasks:
    case SettingRow::ShowNotes:
    case SettingRow::ShowFutureEvents:
    case SettingRow::ShowDueTasks:
    case SettingRow::ShowBirthdays:
    case SettingRow::ShowWeather:
    case SettingRow::WeatherSource:
      return index == 0 ? tr(STR_STATE_ON) : tr(STR_STATE_OFF);
    case SettingRow::ReadingBarPosition:
      return index == 0 ? tr(STR_BOTTOM) : tr(STR_TOP);
    case SettingRow::CalendarDayStarts:
      return hourLabel(index, buffer);
    case SettingRow::CalendarDayEnds:
      return hourLabel(static_cast<uint8_t>(index + 1), buffer);
    case SettingRow::CalendarMonth:
      return index == 0 ? tr(STR_PIM_MARKS) : tr(STR_PIM_TITLES);
    case SettingRow::WeatherStale:
      std::snprintf(buffer, sizeof(buffer), "%u h", static_cast<unsigned>(pim::ui::kWeatherStaleChoices[index]));
      return buffer;
    case SettingRow::WeatherWarn:
    case SettingRow::WeatherWet:
      std::snprintf(buffer, sizeof(buffer), "%u%%", static_cast<unsigned>(pim::ui::kWeatherPercentChoices[index]));
      return buffer;
    case SettingRow::WeatherTemperature:
      return index == 0 ? "\xC2\xB0"
                          "C"
                        : "\xC2\xB0"
                          "F";
    case SettingRow::WeatherWind: {
      const char* units[] = {"mph", "km/h", "m/s"};
      return units[index];
    }
    case SettingRow::WakeLock: {
      if (index == 0) return tr(STR_STATE_OFF);
      if (index == 1) return tr(STR_ALWAYS);  // every wake
      const unsigned minutes = pim::ui::kLockMinuteChoices[index - 2];
      if (minutes % 60 == 0) {
        std::snprintf(buffer, sizeof(buffer), "%u h", minutes / 60);
      } else {
        std::snprintf(buffer, sizeof(buffer), tr(STR_SLEEP_TIMER_VALUE_FORMAT), minutes);
      }
      return buffer;
    }
    case SettingRow::DaysBack:
    case SettingRow::DaysAhead:
      std::snprintf(buffer, sizeof(buffer), "%u", static_cast<unsigned>(pim::ui::kTimelineDayChoices[index]));
      return buffer;
    case SettingRow::HighlightNotes:
      return index == 0 ? tr(STR_PIM_ONE_PER_BOOK) : tr(STR_PIM_ONE_PER_HIGHLIGHT);
    case SettingRow::Density: {
      const char* sizes[] = {tr(STR_PIM_SMALL), tr(STR_PIM_MEDIUM), tr(STR_PIM_LARGE)};
      return sizes[index];
    }
    case SettingRow::FullRefresh: {
      const char* modes[] = {tr(STR_PIM_ON_APP_SWITCH), tr(STR_PIM_EVERY_N_CHANGES), tr(STR_PIM_ONLY_WHEN_ASKED)};
      return modes[index];
    }
    case SettingRow::RefreshEvery:
      std::snprintf(buffer, sizeof(buffer), tr(STR_PIM_CHANGES_FORMAT),
                    static_cast<unsigned>(pim::ui::kRefreshEveryChoices[index]));
      return buffer;
    case SettingRow::FirstWeekday:
      return pim::ui::kEnglishDateNames.weekdays[index];  // names stay English (owner decision)
    case SettingRow::DateOrder:
      // A sample date in each order; names stay English (owner decision).
      pim::ui::formatDate(buffer, sizeof(buffer), kSampleDate, pim::ui::DateStyle::Long,
                          static_cast<pim::ui::DateOrder>(index), pim::ui::kEnglishDateNames);
      return buffer;
    default:
      return "";
  }
}

}  // namespace

const char* PimSettingsScreen::rowLabel(const SettingRow row) { return labelOf(row); }

const char* PimSettingsScreen::currentChoice(const SettingRow row, char (&buffer)[kChoiceTextSize]) {
  return choiceText(row, pim::ui::settingChoice(row, PIM_SERVICE.settings()), buffer);
}

bool PimSettingsScreen::openPage(GfxRenderer& renderer, MappedInputManager& mappedInput, const SettingRow row) {
  switch (row) {
    case SettingRow::Buttons:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenButtonSettings);
      return true;
    case SettingRow::Typing:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenTypingSettings);
      return true;
    case SettingRow::LearnedWords:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenLearnedWords);
      return true;
    case SettingRow::Today:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenTodaySettings);
      return true;
    case SettingRow::TodayWidgets:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenTodayWidgets);
      return true;
    case SettingRow::TodayTimeline:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenTodayTimeline);
      return true;
    case SettingRow::Weather:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenWeatherSettings);
      return true;
    case SettingRow::Security:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenSecuritySettings);
      return true;
    case SettingRow::Calendar:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenCalendarSettings);
      return true;
    case SettingRow::AgendaCategories:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenAgendaCategories);
      return true;
    case SettingRow::WeatherPlaces:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenWeatherPlaces);
      return true;
    default:
      return false;
  }
}

void PimSettingsScreen::showChoices(PimScreen& screen, const SettingRow row, std::function<void(int)> onChoice) {
  const uint8_t count = pim::ui::settingChoiceCount(row);
  if (count == 0) return;
  // Only Refresh every, Date order, the days, the weather rows, Lock on
  // wake and the day's hours build their labels; the popup copies them, so
  // the buffers only live for this call.
  constexpr uint8_t kBuilt =
      std::max({pim::ui::kRefreshEveryChoiceCount, pim::ui::kTimelineDayChoiceCount, pim::ui::kWeatherStaleChoiceCount,
                pim::ui::kWeatherPercentChoiceCount, pim::ui::kWakeLockChoiceCount, pim::ui::kHourChoiceCount});
  char buffers[kBuilt][kChoiceTextSize];
  const char* labels[std::max(pim::ui::kButtonActionCount, kBuilt)];
  for (uint8_t i = 0; i < count; ++i) {
    labels[i] = choiceText(row, i, buffers[i < kBuilt ? i : 0]);
  }
  screen.showOptions(labelOf(row), labels, count, pim::ui::settingChoice(row, PIM_SERVICE.settings()),
                     std::move(onChoice));
}

PimSettingsScreen::PimSettingsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                     const pim::ui::SettingsPage page)
    : PimScreen("PimSettings", renderer, mappedInput, pim::ui::AppSlot::Today), page(page) {}

const char* PimSettingsScreen::title() const {
  switch (page) {
    case pim::ui::SettingsPage::Buttons:
      return tr(STR_PIM_ORGANISER_BUTTONS);
    case pim::ui::SettingsPage::Typing:
      return tr(STR_PIM_TYPING);
    case pim::ui::SettingsPage::Today:
      return tr(STR_PIM_TODAY);
    case pim::ui::SettingsPage::TodayWidgets:
      return tr(STR_PIM_WIDGETS);
    case pim::ui::SettingsPage::TodayTimeline:
      return tr(STR_PIM_TIMELINE);
    case pim::ui::SettingsPage::Weather:
      return tr(STR_PIM_WEATHER);
    case pim::ui::SettingsPage::Security:
      return tr(STR_PIM_SECURITY);
    case pim::ui::SettingsPage::Calendar:
      return tr(STR_PIM_CALENDAR);
    case pim::ui::SettingsPage::AgendaCategories:
      return tr(STR_PIM_CATEGORIES);
    case pim::ui::SettingsPage::Main:
      break;
  }
  return tr(STR_PIM_ORGANISER);
}

void PimSettingsScreen::onEnterScreen() {
  app.on(kRowAction, &PimSettingsScreen::onRowEvent, this);
  loadNotebookNames();
  loadNotebooksText();
  if (page == pim::ui::SettingsPage::AgendaCategories) loadCategoriesText();
}

void PimSettingsScreen::buildContent(UiScreen& screen, const fui::Rect /*content*/) {
  const pim::ui::PimSettings& settings = PIM_SERVICE.settings();
  SettingRow rows[pim::ui::kMaxSettingRows];
  const size_t count = pim::ui::settingRows(page, settings, rows);
  fui::ListItem items[pim::ui::kMaxSettingRows];
  char values[pim::ui::kMaxSettingRows][PimSettingsScreen::kChoiceTextSize];
  for (size_t i = 0; i < count; ++i) {
    items[i].label = labelOf(rows[i]);
    items[i].actionValue = static_cast<int16_t>(rows[i]);
    if (pim::ui::settingChoiceCount(rows[i]) > 0) {
      items[i].value = choiceText(rows[i], pim::ui::settingChoice(rows[i], settings), values[i]);
    } else if (rows[i] == SettingRow::HighlightNotebook) {
      items[i].value = highlightNotebookName.c_str();
    } else if (rows[i] == SettingRow::WordList) {
      items[i].value = wordListLabel(settings.typing.wordList);
    } else if (pim::ui::isWidgetRow(rows[i])) {
      items[i].value = widgetValue(pim::ui::widgetOfRow(rows[i]), values[i]);
    } else if (rows[i] == SettingRow::TimelineNotebooks) {
      items[i].value = notebooksText.empty() ? tr(STR_PIM_ALL) : notebooksText.c_str();
    } else if (pim::ui::isCategoriesRow(rows[i])) {
      const pim::PString& text = categoriesText[static_cast<uint8_t>(pim::ui::kindOfRow(rows[i]))];
      items[i].value = text.empty() ? tr(STR_PIM_ALL) : text.c_str();
    } else if (rows[i] == SettingRow::Pin) {
      items[i].value = PIM_SERVICE.pinSet() ? tr(STR_STATE_ON) : tr(STR_STATE_OFF);
    } else if (rows[i] == SettingRow::PrivateRecords) {
      // Read as one phrase: "Private: shown".
      snprintf(values[i], sizeof(values[i]),
               PIM_SERVICE.privateShown() ? tr(STR_PIM_VIEW_SHOWN_FORMAT) : tr(STR_PIM_VIEW_HIDDEN_FORMAT),
               tr(STR_PIM_PRIVATE));
      items[i].label = values[i];
      items[i].value = "";
    } else if (rows[i] == SettingRow::OwnerInfo) {
      items[i].value = settings.typing.owner.empty() ? tr(STR_NONE_OPT) : settings.typing.owner.c_str();
    } else if (pim::ui::isCalendarViewRow(rows[i])) {
      // Read as one phrase: "Week: hidden".
      snprintf(values[i], sizeof(values[i]),
               pim::ui::viewShown(settings.calendar, pim::ui::viewOfRow(rows[i])) ? tr(STR_PIM_VIEW_SHOWN_FORMAT)
                                                                                  : tr(STR_PIM_VIEW_HIDDEN_FORMAT),
               labelOf(rows[i]));
      items[i].label = values[i];
      items[i].value = "";
    } else if (rows[i] == SettingRow::SdNote || rows[i] == SettingRow::CalendarViews) {
      items[i].isHeader = true;  // a note, not a setting: drawn as text, takes no taps
    } else {
      items[i].value = ">";
    }
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(count);
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = screen.theme().bodyText;
  props.valueText = screen.theme().bodyText;
  props.rowHeight = kRowHeight;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  props.headerText = screen.theme().smallText;
  props.headerUnderline = false;
  screen.list(props);
}

void PimSettingsScreen::openRow(const SettingRow row) {
  app.clearTapFlash();
  if (openPage(renderer, mappedInput, row)) return;
  if (row == SettingRow::HighlightNotebook) {
    pickNotebook();
    return;
  }
  if (row == SettingRow::WordList) {
    pickWordList();
    return;
  }
  if (pim::ui::isWidgetRow(row)) {
    chooseWidgetAction(pim::ui::widgetOfRow(row));
    return;
  }
  if (row == SettingRow::TimelineNotebooks) {
    chooseTimelineNotebooks();
    return;
  }
  if (pim::ui::isCategoriesRow(row)) {
    chooseAgendaCategories(pim::ui::kindOfRow(row), 0, 0);
    return;
  }
  if (pim::ui::isCalendarViewRow(row)) {
    chooseCalendarView(pim::ui::viewOfRow(row));
    return;
  }
  if (row == SettingRow::Pin) {
    choosePin();
    return;
  }
  if (row == SettingRow::PrivateRecords) {
    togglePrivate([this]() { requestUpdate(); });
    return;
  }
  if (row == SettingRow::OwnerInfo) {
    editOwnerInfo();
    return;
  }
  showChoices(*this, row, [this, row](const int index) {
    saveChoice(row, index);
    requestUpdate();
  });
}

void PimSettingsScreen::saveChoice(const SettingRow row, const int index) {
  if (index < 0 || index >= pim::ui::settingChoiceCount(row)) return;
  pim::ui::PimSettings settings = PIM_SERVICE.settings();
  bool saved = false;
  switch (pim::ui::applySettingChoice(row, static_cast<uint8_t>(index), settings)) {
    case pim::ui::kAreaHome:
      saved = PIM_SERVICE.setHome(settings.home);
      break;
    case pim::ui::kAreaNavigation:
      saved = PIM_SERVICE.setNavigation(settings.navigation);
      break;
    case pim::ui::kAreaSecurity:
      saved = PIM_SERVICE.setTyping(settings.typing);
      break;
    case pim::ui::kAreaWeather:
      saved = PIM_SERVICE.setWeather(settings.weather);
      break;
    case pim::ui::kAreaItems:
      saved = PIM_SERVICE.setItems(settings.items);
      break;
    case pim::ui::kAreaCalendar:
      saved = PIM_SERVICE.setCalendar(settings.calendar);
      break;
    default:
      saved = PIM_SERVICE.setAppearance(settings.appearance);
      break;
  }
  if (!saved) LOG_ERR("PIM", "Setting not saved");
}

// A Calendar view's choices (moved from the Calendar's Show..., owner
// 2026-12-14): only what it can do. The last shown view can't be hidden,
// and says so.
// A hidden view the Calendar was left in reopens as the row's first.
void PimSettingsScreen::chooseCalendarView(const uint8_t view) {
  using pim::ui::CalendarSettings;
  enum Act : uint8_t { kToggle, kLeft, kRight };
  const CalendarSettings& calendar = PIM_SERVICE.settings().calendar;
  uint8_t place = 0;
  while (place < CalendarSettings::kViews && calendar.views[place] != view) ++place;
  const bool shown = place < calendar.viewCount;
  Act acts[3];
  const char* labels[3];
  int count = 0;
  if (!shown || calendar.viewCount > 1) {
    acts[count] = kToggle;
    labels[count++] = shown ? tr(STR_HIDE) : tr(STR_SHOW);
  }
  if (shown && place > 0) {
    acts[count] = kLeft;
    labels[count++] = tr(STR_PIM_MOVE_LEFT);
  }
  if (shown && place + 1 < calendar.viewCount) {
    acts[count] = kRight;
    labels[count++] = tr(STR_PIM_MOVE_RIGHT);
  }
  if (count == 0) {  // the only view
    showMessage(pim_rows::calendarViewName(static_cast<pim::ui::CalendarViewId>(view)), tr(STR_PIM_ONE_VIEW_SHOWN));
    return;
  }
  showOptions(pim_rows::calendarViewName(static_cast<pim::ui::CalendarViewId>(view)), labels, count, 0,
              [this, view, shown, acts, count](const int action) {
                if (action < 0 || action >= count) return;
                CalendarSettings changed = PIM_SERVICE.settings().calendar;
                const bool done = acts[action] == kToggle
                                      ? pim::ui::showView(changed, view, !shown)
                                      : pim::ui::moveView(changed, view, acts[action] == kLeft ? -1 : 1);
                if (done && !PIM_SERVICE.setCalendar(changed)) LOG_ERR("PIM", "Calendar views not saved");
                requestUpdate();
              });
}

// No PIN: New PIN, Confirm. A PIN: Change (Current PIN, New PIN, Confirm)
// or Remove (Current PIN). An unreadable PIN can't be entered, so it is
// changed or removed without it: whoever could damage the record has the
// card, and the records on it, already.
void PimSettingsScreen::choosePin() {
  if (!PIM_SERVICE.isOpen()) return;
  if (!PIM_SERVICE.pinSet()) {
    chooseNewPin([this]() { requestUpdate(); });
    return;
  }
  const char* options[] = {tr(STR_PIM_CHANGE), tr(STR_PIM_REMOVE)};
  showOptions(tr(STR_PIM_PIN), options, 2, 0, [this](const int choice) {
    if (choice < 0 || choice > 1) return;
    auto act = [this, choice]() {
      if (choice == 0) {
        chooseNewPin([this]() { requestUpdate(); });
        return;
      }
      if (!PIM_SERVICE.removePin()) showMessage(tr(STR_PIM_PIN), tr(STR_PIM_NOT_SAVED));
      requestUpdate();
    };
    if (PIM_SERVICE.pinUnreadable()) {
      act();
    } else {
      askPin(tr(STR_PIM_CURRENT_PIN), act);
    }
  });
}

// The keyboard with the owner information; an empty entry removes it.
void PimSettingsScreen::editOwnerInfo() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::PString& owner = PIM_SERVICE.settings().typing.owner;
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_OWNER_INFO),
                                                       std::string(owner.c_str(), owner.size()),
                                                       PimEditorActivity::Mode::Title, pim::ui::kOwnerInfoMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: owner keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    const size_t start = text.find_first_not_of(' ');
    const size_t end = text.find_last_not_of(' ');
    pim::ui::TypingSettings typing = PIM_SERVICE.settings().typing;
    if (start == std::string::npos) {
      typing.owner.clear();
    } else {
      const char* kept = text.c_str() + start;
      typing.owner.assign(kept, pim::ui::utf8Cut(kept, end + 1 - start, pim::ui::kOwnerInfoMax));
    }
    if (!PIM_SERVICE.setTyping(typing)) showMessage(tr(STR_PIM_OWNER_INFO), tr(STR_PIM_NOT_SAVED));
    requestUpdate();
  });
}

void PimSettingsScreen::pickNotebook() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::RecordId current = PIM_SERVICE.settings().items.highlightNotebook;
  // Starts as the current choice, so closing the picker changes nothing.
  auto choice = std::make_shared<pim::RecordId>(current);
  startActivityForResult(
      // None is the default notebook ("Default").
      std::make_unique<NotebookPickerScreen>(renderer, mappedInput, appSlot(), choice, current, true,
                                             tr(STR_DEFAULT_VALUE)),
      [this, choice](const ActivityResult&) {
        pim::ui::ItemSettings items = PIM_SERVICE.settings().items;
        items.highlightNotebook = *choice;
        if (!PIM_SERVICE.setItems(items)) LOG_ERR("PIM", "Setting not saved");
        loadNotebookNames();
        requestUpdate();
      });
}

// The lists found in /CrossPDA/words, and the chosen one even if its file is
// gone, so the popup always shows the current choice.
void PimSettingsScreen::pickWordList() {
  if (!PIM_SERVICE.isOpen()) return;
  pim::PVector<pim::PString> found;
  PIM_SERVICE.wordLists(found);
  const pim::PString& current = PIM_SERVICE.settings().typing.wordList;
  if (std::find(found.begin(), found.end(), current) == found.end()) found.insert(found.begin(), current);
  if (found.size() > kMaxWordLists) found.resize(kMaxWordLists);
  const char* labels[kMaxWordLists];
  int chosen = 0;
  for (size_t i = 0; i < found.size(); ++i) {
    labels[i] = wordListLabel(found[i]);
    if (found[i] == current) chosen = static_cast<int>(i);
  }
  auto names = std::make_shared<pim::PVector<pim::PString>>(std::move(found));
  showOptions(tr(STR_PIM_WORD_LIST), labels, static_cast<uint8_t>(names->size()), chosen,
              [this, names](const int index) {
                if (index < 0 || index >= static_cast<int>(names->size())) return;
                pim::ui::TypingSettings typing = PIM_SERVICE.settings().typing;
                typing.wordList = (*names)[index];
                if (!PIM_SERVICE.setTyping(typing)) LOG_ERR("PIM", "Setting not saved");
                requestUpdate();
              });
}

// Show or hide, move up or down, and the widget's own option.
void PimSettingsScreen::chooseWidgetAction(const pim::ui::WidgetKind widget) {
  using pim::ui::WidgetKind;
  enum Act : uint8_t { kToggle, kUp, kDown, kOption };
  const pim::ui::WidgetSettings& now = PIM_SERVICE.settings().home.widgets;
  const bool shown = pim::ui::widgetShown(now, widget);
  // With weather off, its widget can't be turned on (spec pim-home).
  if (widget == WidgetKind::Weather && !shown && weatherOff()) return;
  uint8_t at = 0;
  while (at < now.shownCount && now.order[at] != static_cast<uint8_t>(widget)) ++at;
  std::array<Act, 4> acts{};
  const char* labels[4];
  char option[kChoiceTextSize];
  int count = 0;
  acts[count] = kToggle;
  labels[count++] = shown ? tr(STR_HIDE) : tr(STR_SHOW);
  if (shown && at > 0) {
    acts[count] = kUp;
    labels[count++] = tr(STR_PIM_MOVE_UP);
  }
  if (shown && at + 1 < now.shownCount) {
    acts[count] = kDown;
    labels[count++] = tr(STR_PIM_MOVE_DOWN);
  }
  if (widget == WidgetKind::Schedule || widget == WidgetKind::DueTasks) {
    acts[count] = kOption;
    labels[count++] = widgetOption(widget, option);
  }
  showOptions(pim_rows::widgetName(widget), labels, count, 0, [this, widget, acts, count](const int action) {
    if (action < 0 || action >= count) return;
    pim::ui::HomeSettings home = PIM_SERVICE.settings().home;
    switch (acts[action]) {
      case kToggle:
        pim::ui::showWidget(home.widgets, widget, !pim::ui::widgetShown(home.widgets, widget));
        break;
      case kUp:
      case kDown:
        pim::ui::moveWidget(home.widgets, widget, acts[action] == kUp ? -1 : 1);
        break;
      case kOption:
        chooseWidgetOption(widget);
        return;
    }
    if (!PIM_SERVICE.setHome(home)) LOG_ERR("PIM", "Setting not saved");
    requestUpdate();
  });
}

// Off, or On (the schedule and due tasks widgets: their choice).
const char* PimSettingsScreen::widgetValue(const pim::ui::WidgetKind widget, char (&buffer)[kChoiceTextSize]) {
  if (widget == pim::ui::WidgetKind::Weather && weatherOff()) return tr(STR_DISABLED);
  if (!pim::ui::widgetShown(PIM_SERVICE.settings().home.widgets, widget)) return tr(STR_STATE_OFF);
  if (widget == pim::ui::WidgetKind::Schedule || widget == pim::ui::WidgetKind::DueTasks) {
    return widgetOption(widget, buffer);
  }
  return tr(STR_STATE_ON);
}

const char* PimSettingsScreen::widgetOption(const pim::ui::WidgetKind widget, char (&buffer)[kChoiceTextSize]) {
  const pim::ui::WidgetSettings& widgets = PIM_SERVICE.settings().home.widgets;
  if (widget == pim::ui::WidgetKind::Schedule) {
    return widgets.scheduleDays > 1 ? tr(STR_PIM_VIEW_WEEK) : tr(STR_PIM_TODAY);
  }
  const char* modes[] = {tr(STR_PIM_TODAY), tr(STR_PIM_TODAY_AND_OVERDUE), tr(STR_PIM_OPEN_TASKS)};
  std::snprintf(buffer, sizeof(buffer), "%s", modes[static_cast<uint8_t>(widgets.dueTasks) % 3]);
  return buffer;
}

void PimSettingsScreen::chooseWidgetOption(const pim::ui::WidgetKind widget) {
  const pim::ui::WidgetSettings& widgets = PIM_SERVICE.settings().home.widgets;
  if (widget == pim::ui::WidgetKind::Schedule) {
    const char* labels[] = {tr(STR_PIM_TODAY), tr(STR_PIM_VIEW_WEEK)};
    showOptions(pim_rows::widgetName(widget), labels, 2, widgets.scheduleDays > 1 ? 1 : 0, [this](const int choice) {
      if (choice < 0 || choice > 1) return;
      pim::ui::HomeSettings home = PIM_SERVICE.settings().home;
      home.widgets.scheduleDays = kScheduleDayChoices[choice];
      if (!PIM_SERVICE.setHome(home)) LOG_ERR("PIM", "Setting not saved");
      requestUpdate();
    });
    return;
  }
  const char* labels[] = {tr(STR_PIM_TODAY), tr(STR_PIM_TODAY_AND_OVERDUE), tr(STR_PIM_OPEN_TASKS)};
  showOptions(pim_rows::widgetName(widget), labels, 3, static_cast<uint8_t>(widgets.dueTasks),
              [this](const int choice) {
                if (choice < 0 || choice > 2) return;
                pim::ui::HomeSettings home = PIM_SERVICE.settings().home;
                home.widgets.dueTasks = static_cast<pim::ui::DueTasksShown>(choice);
                if (!PIM_SERVICE.setHome(home)) LOG_ERR("PIM", "Setting not saved");
                requestUpdate();
              });
}

// All clears the list; Notebooks opens the picker, and the notebook picked
// is added, or taken out if it was in the list.
void PimSettingsScreen::chooseTimelineNotebooks() {
  if (!PIM_SERVICE.isOpen()) return;
  const char* labels[] = {tr(STR_PIM_ALL), tr(STR_PIM_NOTEBOOKS)};
  const bool all = PIM_SERVICE.settings().home.timeline.notebooks.empty();
  showOptions(tr(STR_PIM_NOTEBOOKS), labels, 2, all ? 0 : 1, [this](const int choice) {
    if (choice == 0) {
      pim::ui::HomeSettings home = PIM_SERVICE.settings().home;
      home.timeline.notebooks.clear();
      if (!PIM_SERVICE.setHome(home)) LOG_ERR("PIM", "Setting not saved");
      loadNotebooksText();
      requestUpdate();
      return;
    }
    if (choice != 1) return;
    const pim::PVector<pim::RecordId>& chosen = PIM_SERVICE.settings().home.timeline.notebooks;
    const pim::RecordId current = chosen.empty() ? pim::RecordId{} : chosen.front();
    auto picked = std::make_shared<pim::RecordId>();
    startActivityForResult(
        std::make_unique<NotebookPickerScreen>(renderer, mappedInput, appSlot(), picked, current, false),
        [this, picked](const ActivityResult&) {
          if (*picked != pim::RecordId{}) {
            pim::ui::HomeSettings home = PIM_SERVICE.settings().home;
            pim::PVector<pim::RecordId>& list = home.timeline.notebooks;
            const auto found = std::find(list.begin(), list.end(), *picked);
            if (found != list.end()) {
              list.erase(found);
            } else if (list.size() < pim::ui::kMaxTimelineNotebooks) {
              list.push_back(*picked);
            }
            if (!PIM_SERVICE.setHome(home)) LOG_ERR("PIM", "Setting not saved");
          }
          loadNotebooksText();
          requestUpdate();
        });
  });
}

// "Work", or "Work +2" for more than one; empty for every notebook.
void PimSettingsScreen::loadNotebooksText() {
  pim::PString text;
  if (PIM_SERVICE.isOpen()) {
    const pim::PVector<pim::RecordId>& chosen = PIM_SERVICE.settings().home.timeline.notebooks;
    size_t named = 0;
    for (const pim::RecordId& id : chosen) {
      const pim::Notebook* book = PIM_SERVICE.store().notebook(id);
      if (book == nullptr) continue;
      if (named++ == 0) text = book->name;
    }
    if (named > 1) {
      char more[12];
      std::snprintf(more, sizeof(more), " +%u", static_cast<unsigned>(named - 1));
      text += more;
    }
  }
  RenderLock lock;
  notebooksText = std::move(text);
}

// A page of the categories (spec pim-timeline "Agenda by category"): All
// shows every category and closes; a tap on None or a category ticks or
// unticks it (toggleAgendaCategory()) and the page shows again, the ticked
// ones read as "Work: shown"; Previous and Next turn pages. Changes are
// saved at once.
void PimSettingsScreen::chooseAgendaCategories(const pim::ui::AgendaKind kind, const size_t page, const int current) {
  if (!PIM_SERVICE.isOpen()) return;
  using pim::ui::FilterLine;
  const pim::PimStore& store = PIM_SERVICE.store();
  pim::PVector<pim::RecordId> tags = pim::ui::categories(store);
  FilterLine onPage[pim::ui::kFilterPageLines];
  const size_t count = pim::ui::filterPage(tags.size(), page, onPage);
  std::array<FilterLine, pim::ui::kFilterPageLines> lines{};  // kept by the popup's handler
  std::copy(onPage, onPage + count, lines.begin());
  const pim::ui::AgendaCategories shown =
      pim::ui::liveAgendaCategories(store, PIM_SERVICE.settings().home.timeline.categories[static_cast<uint8_t>(kind)]);
  // Built here, as the popup copies its labels.
  std::array<std::array<char, kChoiceTextSize + 16>, pim::ui::kFilterPageLines> texts{};
  const char* options[pim::ui::kFilterPageLines];
  // With every category shown, the lines are plain names and All is current.
  const auto ticked = [&](const size_t i, const char* name, const bool on) {
    if (shown.all()) {
      options[i] = name;
      return;
    }
    std::snprintf(texts[i].data(), texts[i].size(), on ? tr(STR_PIM_VIEW_SHOWN_FORMAT) : tr(STR_PIM_VIEW_HIDDEN_FORMAT),
                  name);
    options[i] = texts[i].data();
  };
  for (size_t i = 0; i < count; ++i) {
    switch (lines[i].kind) {
      case FilterLine::Kind::All:
        options[i] = tr(STR_PIM_ALL);
        break;
      case FilterLine::Kind::None:
        ticked(i, tr(STR_NONE_OPT), shown.none);
        break;
      case FilterLine::Kind::Category: {
        const pim::RecordId& tag = tags[lines[i].index];
        ticked(i, store.tag(tag)->name.c_str(),
               std::find(shown.tags.begin(), shown.tags.end(), tag) != shown.tags.end());
        break;
      }
      case FilterLine::Kind::Previous:
        options[i] = tr(STR_PIM_PREVIOUS);
        break;
      case FilterLine::Kind::Next:
        options[i] = tr(STR_PIM_NEXT);
        break;
    }
  }
  showOptions(labelOf(pim::ui::rowOfKind(kind)), options, static_cast<int>(count), current,
              [this, kind, page, count, lines, tags = std::move(tags)](const int choice) {
                if (choice < 0 || static_cast<size_t>(choice) >= count) return;
                const FilterLine line = lines[choice];
                if (line.kind == FilterLine::Kind::Previous || line.kind == FilterLine::Kind::Next) {
                  chooseAgendaCategories(kind, line.kind == FilterLine::Kind::Next ? page + 1 : (page > 0 ? page - 1 : 0),
                                         0);
                  return;
                }
                pim::ui::HomeSettings home = PIM_SERVICE.settings().home;
                pim::ui::AgendaCategories& chosen = home.timeline.categories[static_cast<uint8_t>(kind)];
                // Gone and case-duplicate tags dropped first, so a list of
                // only gone ones acts as All.
                chosen = pim::ui::liveAgendaCategories(PIM_SERVICE.store(), chosen);
                const bool reopen = line.kind != FilterLine::Kind::All;
                if (line.kind == FilterLine::Kind::All) {
                  chosen = pim::ui::AgendaCategories{};
                } else if (!pim::ui::toggleAgendaCategory(
                               chosen, line.kind == FilterLine::Kind::None ? pim::RecordId{} : tags[line.index])) {
                  char text[64];
                  std::snprintf(text, sizeof(text), tr(STR_PIM_TICK_LIMIT_FORMAT),
                                static_cast<unsigned>(pim::ui::kMaxAgendaCategories));
                  showMessage(labelOf(pim::ui::rowOfKind(kind)), text,
                              [this, kind, page, choice]() { chooseAgendaCategories(kind, page, choice); });
                  return;
                }
                if (!PIM_SERVICE.setHome(home)) LOG_ERR("PIM", "Setting not saved");
                loadCategoriesText();
                requestUpdate();
                if (reopen) chooseAgendaCategories(kind, page, choice);
              });
}

// Per kind: "Work", "Work +2" for more, empty for all; None counts as one.
void PimSettingsScreen::loadCategoriesText() {
  std::array<pim::PString, pim::ui::kAgendaKinds> texts;
  if (PIM_SERVICE.isOpen()) {
    const pim::PimStore& store = PIM_SERVICE.store();
    for (uint8_t kind = 0; kind < pim::ui::kAgendaKinds; ++kind) {
      const pim::ui::AgendaCategories shown =
          pim::ui::liveAgendaCategories(store, PIM_SERVICE.settings().home.timeline.categories[kind]);
      size_t named = 0;
      if (shown.none) {
        texts[kind] = tr(STR_NONE_OPT);
        ++named;
      }
      for (const pim::RecordId& id : shown.tags) {
        if (named++ == 0) texts[kind] = store.tag(id)->name;
      }
      if (named > 1) {
        char more[12];
        std::snprintf(more, sizeof(more), " +%u", static_cast<unsigned>(named - 1));
        texts[kind] += more;
      }
    }
  }
  RenderLock lock;
  for (uint8_t kind = 0; kind < pim::ui::kAgendaKinds; ++kind) categoriesText[kind] = std::move(texts[kind]);
}

void PimSettingsScreen::loadNotebookNames() {
  const pim::Notebook* highlights = nullptr;
  if (PIM_SERVICE.isOpen()) {
    const pim::PimStore& store = PIM_SERVICE.store();
    const pim::ui::ItemSettings& items = PIM_SERVICE.settings().items;
    highlights = store.notebook(items.highlightNotebook);
    if (highlights == nullptr) highlights = store.notebook(store.defaultNotebook());
  }
  RenderLock lock;
  highlightNotebookName = highlights ? highlights->name : pim::PString();
}

void PimSettingsScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  static_cast<PimSettingsScreen*>(user)->openRow(static_cast<SettingRow>(event.value));
}

#endif  // CROSSPDA_PIM
