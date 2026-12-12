#pragma once

namespace savedwifi {

// Joins a saved Wi-Fi network, for short background work: the sleep join and
// the organiser's weather worker. Call WIFI_STORE.loadFromFile() first. One
// saved network is tried directly. With several, a scan finds the ones in
// range: the last used first, then the strongest, two at most. Each gets 10
// seconds. `expired`, if set, is polled while joining and ends the attempt
// early. On success, modem sleep is off and a clock sync is started.
// Blocking. Defined in main.cpp, beside the sleep join.
bool join(bool (*expired)() = nullptr);

}  // namespace savedwifi
