#if CROSSPDA_PIM

#include "PimDeviceTime.h"

#include "util/Timezones.h"

namespace pim_time {

pim::ui::PosixZone deviceZone() {
  char rule[48];
  timezones::activeRule(rule, sizeof(rule));
  pim::ui::PosixZone zone;
  if (!pim::ui::parsePosixZone(rule, zone)) pim::ui::parsePosixZone("UTC0", zone);
  return zone;
}

DeviceLocalTime::DeviceLocalTime() : zone(deviceZone()) {}

}  // namespace pim_time

#endif  // CROSSPDA_PIM
