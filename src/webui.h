#pragma once
#include <Arduino.h>
#include <functional>

#include "settings.h"

// A small settings page served on the home Wi-Fi at http://runner-clock.local
// (or the clock's IP). It only changes the goal and time zone; Wi-Fi and Strava
// details stay on the setup page, so nothing secret is ever served here.
namespace webui {
// statusLines: one short line per call (sync time, miles, version) for the page.
// onSaved: called after the goal or time zone changed, so the screen can redraw.
void begin(Settings& cfg, std::function<String()> statusLines, std::function<void()> onSaved);
void handle();  // call often from loop()
}  // namespace webui
