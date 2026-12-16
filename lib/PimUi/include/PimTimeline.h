#pragma once

// Local time for the organiser's day-based views (the Agenda, PimAgenda.h;
// the Calendar's event times, PimEventTime.h). The Today timeline that
// first used it was replaced by the Agenda (design D40).
#include <cstdint>

namespace pim::ui {

// Converts stored times (milliseconds since 1970, UTC) to the local date and
// minute of the day, and back.
class LocalTime {
 public:
  virtual void split(int64_t ms, uint32_t& date, uint16_t& minute) const = 0;
  virtual int64_t join(uint32_t date, uint16_t minute) const = 0;

 protected:
  ~LocalTime() = default;
};

// A fixed offset from UTC, in minutes, for the tests. The device uses a
// ZoneTime on its own rule (PimTimeZone.h, PimRowText.h).
class FixedOffsetTime final : public LocalTime {
 public:
  explicit FixedOffsetTime(int32_t offsetMinutes = 0) : offset(offsetMinutes) {}
  void split(int64_t ms, uint32_t& date, uint16_t& minute) const override;
  int64_t join(uint32_t date, uint16_t minute) const override;

 private:
  int32_t offset;
};

}  // namespace pim::ui
