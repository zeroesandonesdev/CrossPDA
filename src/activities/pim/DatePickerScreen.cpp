#if CROSSPDA_PIM

#include "DatePickerScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimDateFormat.h>
#include <PimRecurrence.h>

#include <cstdio>

#include "PimService.h"
#include "activities/RenderLock.h"

namespace fui = freeink::ui;

namespace {

fui::Rect toRect(const pim::ui::FrameRect& r) { return fui::Rect{r.x, r.y, r.width, r.height}; }

// With no clock and no year to start from: the year the firmware was built.
constexpr int kBuildYear =
    (__DATE__[7] - '0') * 1000 + (__DATE__[8] - '0') * 100 + (__DATE__[9] - '0') * 10 + (__DATE__[10] - '0');

}  // namespace

DatePickerScreen::DatePickerScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::AppSlot app,
                                   const char* title, uint32_t initial, std::shared_ptr<uint32_t> picked)
    : PimScreen("PimDatePicker", renderer, mappedInput, app), heading(title), picked(std::move(picked)) {
  uint32_t today = 0;
  uint32_t seconds = 0;
  if (!PIM_SERVICE.localNow(today, seconds)) today = 0;
  if (initial == 0) initial = today;
  const auto initialYear = static_cast<int>(initial / 10000);
  const auto initialMonth = static_cast<int>(initial / 100 % 100);
  // A date with no year (a birthday) or no clock: a year the picker can show.
  thisYear = today != 0 ? static_cast<int>(today / 10000) : (initialYear >= 1900 ? initialYear : kBuildYear);
  year = initialYear >= 1900 ? initialYear : thisYear;
  month = initialMonth >= 1 && initialMonth <= 12 ? initialMonth : 1;
  day = pim::ui::clampDay(year, month, static_cast<int>(initial % 100));
}

void DatePickerScreen::onEnterScreen() { app.on(kContentAction, &DatePickerScreen::onContentEvent, this); }

bool DatePickerScreen::onBack() {
  app.clearTapFlash();
  finish();
  return true;
}

void DatePickerScreen::show(const int newYear, const int newMonth) {
  year = newYear;
  month = newMonth;
  day = pim::ui::clampDay(year, month, day);
}

void DatePickerScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  // Side margins, and a gap under the title row so a chosen year doesn't join the title tab.
  constexpr int16_t kSide = 8;
  constexpr int16_t kTop = 8;
  laidOut = pim::ui::layoutDatePicker(
      pim::ui::FrameRect{static_cast<int16_t>(content.x + kSide), static_cast<int16_t>(content.y + kTop),
                         static_cast<int16_t>(content.width - 2 * kSide), static_cast<int16_t>(content.height - kTop)},
      layout);
  if (!laidOut) {
    LOG_ERR("PIM", "Date picker: no room");
    return;
  }
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const int16_t line = target.lineHeight(theme.fontBody);
  // A box: outlined, or filled with white text when it is the one chosen.
  const auto box = [&](const pim::ui::FrameRect& r, const char* label, const bool chosen) {
    const fui::Rect rect = toRect(r);
    if (chosen) {
      target.fill(rect, ink);
    } else {
      target.stroke(rect, ink, 1);
    }
    fui::TextStyle text = theme.bodyText;
    text.align = fui::TextAlign::Center;
    text.color = chosen ? fui::Color::White : fui::Color::Black;
    target.text(fui::Rect{rect.x, static_cast<int16_t>(rect.y + (rect.height - line) / 2), rect.width, line}, label,
                text);
  };
  char label[16];
  for (int i = 0; i < 2; ++i) {
    snprintf(label, sizeof(label), "%d", thisYear + i);
    box(layout.years[i], label, year == thisYear + i);
  }
  // Other...: shows the year chosen from it.
  const bool other = year != thisYear && year != thisYear + 1;
  if (other) snprintf(label, sizeof(label), "%d...", year);
  box(layout.years[2], other ? label : tr(STR_PIM_OTHER_YEAR), other);
  const pim::ui::DateNames& names = pim::ui::kEnglishDateNames;
  for (int i = 0; i < 12; ++i) box(layout.months[i], names.months[i], month == i + 1);
  const int dayCount = pim::daysInMonth(year, month);
  for (int i = 0; i < dayCount; ++i) {
    snprintf(label, sizeof(label), "%d", i + 1);
    box(layout.days[i], label, day == i + 1);
  }
  // One tap area for the content; onContentEvent() finds the box.
  screen.frame().hit(content, kContentAction, 0, fui::InputTouch);
}

void DatePickerScreen::onContentEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<DatePickerScreen*>(user);
  int x = 0;
  int y = 0;
  if (!self->mappedInput.wasScreenTapped(x, y)) return;  // the tap being routed
  pim::ui::PickerHit hit;
  {
    RenderLock lock;
    if (!self->laidOut) return;
    hit = pim::ui::datePickerHit(self->layout, pim::daysInMonth(self->year, self->month), static_cast<int16_t>(x),
                                 static_cast<int16_t>(y));
  }
  self->onHit(hit);
}

void DatePickerScreen::onHit(const pim::ui::PickerHit hit) {
  switch (hit.kind) {
    case pim::ui::PickerHit::Kind::Year:
      if (hit.index == 2) {
        pickOtherYear();
        return;
      }
      {
        RenderLock lock;
        show(thisYear + hit.index, month);
      }
      requestUpdate();
      return;
    case pim::ui::PickerHit::Kind::Month: {
      RenderLock lock;
      show(year, hit.index);
    }
      requestUpdate();
      return;
    case pim::ui::PickerHit::Kind::Day:
      *picked = static_cast<uint32_t>(year * 10000 + month * 100 + hit.index);
      app.clearTapFlash();
      finish();
      return;
    case pim::ui::PickerHit::Kind::None:
      return;
  }
}

void DatePickerScreen::pickOtherYear() {
  char years[pim::ui::kPickerYearChoices][8];  // short-lived: the popup copies them
  const char* options[pim::ui::kPickerYearChoices];
  int current = pim::ui::kPickerYearsBack;
  for (int i = 0; i < pim::ui::kPickerYearChoices; ++i) {
    const int shown = pim::ui::pickerYearAt(thisYear, i);
    snprintf(years[i], sizeof(years[i]), "%d", shown);
    options[i] = years[i];
    if (shown == year) current = i;
  }
  showOptions(tr(STR_PIM_YEAR), options, pim::ui::kPickerYearChoices, current, [this](const int choice) {
    if (choice < 0 || choice >= pim::ui::kPickerYearChoices) return;
    {
      RenderLock lock;
      show(pim::ui::pickerYearAt(thisYear, choice), month);
    }
    requestUpdate();
  });
}

void PimScreen::pickDate(const char* title, const uint32_t initial, std::function<void(uint32_t)> onDate) {
  auto picked = std::make_shared<uint32_t>(0);
  auto screen = makeUniqueNoThrow<DatePickerScreen>(renderer, mappedInput, appSlot(), title, initial, picked);
  if (!screen) {
    LOG_ERR("PIM", "OOM: date picker");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(screen), [picked, onDate = std::move(onDate)](const ActivityResult&) {
    if (*picked != 0) onDate(*picked);
  });
}

#endif  // CROSSPDA_PIM
