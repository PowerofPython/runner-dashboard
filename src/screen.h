#pragma once
#include <Arduino.h>
#include "goal.h"
#include "strava.h"

namespace screen {
void begin();
void showStats(const RunStats& r, const Goal& goal);
void showMessage(const String& title, const String& line1, const String& line2 = "");
// Setup instructions with the setup Wi-Fi password in large type.
void showSetup(const char* apName, const String& password, int timeoutMin);
}  // namespace screen
