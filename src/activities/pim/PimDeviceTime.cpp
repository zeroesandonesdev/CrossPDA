#if CROSSPDA_PIM

#include "PimDeviceTime.h"

#include <PimEventTime.h>

#include "util/Timezones.h"

namespace pim_time {

void deviceRule(char* out, const size_t size) { timezones::activeRule(out, size); }

pim::ui::PosixZone deviceZone() {
  char rule[48];
  timezones::activeRule(rule, sizeof(rule));
  pim::ui::PosixZone zone;
  if (!pim::ui::parsePosixZone(rule, zone)) pim::ui::parsePosixZone("UTC0", zone);
  return zone;
}

DeviceLocalTime::DeviceLocalTime() : zone(deviceZone()) {}

const char* tableRule(const uint8_t index) {
  return index < timezones::count() ? timezones::table()[index].posixTz : nullptr;
}

const char* eventZoneName(const pim::PimStore& store, const pim::ItemSummary& event) {
  const int index = pim::ui::eventZoneIndex(store, event.zone);
  return index >= 0 && static_cast<size_t>(index) < timezones::count() ? timezones::table()[index].name : nullptr;
}

}  // namespace pim_time

#endif  // CROSSPDA_PIM
