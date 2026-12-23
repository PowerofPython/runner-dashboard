#pragma once
#include <Arduino.h>
#include <functional>

#include "settings.h"

// A small settings page served on the home Wi-Fi at http://runner-clock.local
// (or the clock's IP). It only changes the goal, time zone and picture; Wi-Fi and Strava
// details stay on the setup page, so nothing secret is ever served here.
namespace webui {
// statusLines: one short line per call (sync time, miles, version) for the page.
// onSaved: called after a change, so the screen can redraw. Its argument is true when the
// goal or time zone changed, which needs fresh numbers from Strava.
void begin(Settings& cfg, std::function<String()> statusLines, std::function<void(bool)> onSaved);
void handle();  // call often from loop()
}  // namespace webui
