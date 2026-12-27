#pragma once

#include <cstdint>

// Which background jobs use the Wi-Fi radio (hub-desktop-redesign 11.2
// review): device sync, the News refresh and the weather job. The last job
// to end turns the radio off, if a job joined it; a radio that a screen (the
// web server, a Wi-Fi screen) or the user joined is left alone. Any task.
namespace radio_owner {

enum Owner : uint8_t { kSync = 1, kNews = 2, kWeather = 4 };

// At a job's start. `alreadyJoined`: Wi-Fi was joined before this job.
void take(Owner who, bool alreadyJoined);
// At a job's end. True when the caller turns the radio off now: no other job
// uses it and a job joined it. `mayTurnOff` false (a sleep, a screen that
// takes the radio): nothing is turned off, and a later job's end still may.
bool release(Owner who, bool mayTurnOff);
// A screen takes the radio (the web server, a Wi-Fi screen, USB Drive): the
// radio is that screen's now, whoever joined it.
void screenTakes();

}  // namespace radio_owner
