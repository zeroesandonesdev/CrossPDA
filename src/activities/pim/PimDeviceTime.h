#pragma once

#if CROSSPDA_PIM

#include <PimTimeZone.h>

// The device's time zone for organiser times (design D19).
namespace pim_time {

// The rule CrossPoint's clock uses (timezones::activeRule), read when this
// is made, without the C library's global TZ, which NTP sync switches to
// UTC for a moment. Any task.
class DeviceLocalTime final : public pim::ui::LocalTime {
 public:
  DeviceLocalTime();
  void split(int64_t ms, uint32_t& date, uint16_t& minute) const override { zone.split(ms, date, minute); }
  int64_t join(uint32_t date, uint16_t minute) const override { return zone.join(date, minute); }
  const pim::ui::ZoneTime& zoneTime() const { return zone; }

 private:
  pim::ui::ZoneTime zone;
};

// The device's zone rule, parsed; UTC if it doesn't parse.
pim::ui::PosixZone deviceZone();

}  // namespace pim_time

#endif  // CROSSPDA_PIM
