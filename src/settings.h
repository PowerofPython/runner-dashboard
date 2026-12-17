#pragma once
#include <Arduino.h>
#include "config.h"

// Per-clock settings, kept in flash (NVS) so the published firmware holds no secrets.
struct Settings {
  String wifiSsid;
  String wifiPass;
  String clientId;
  String clientSecret;
  String refreshToken;
  String tz = DEFAULT_TZ;
  int goalMiles = DEFAULT_GOAL_MILES;

  bool complete() const {
    return wifiSsid.length() && clientId.length() && clientSecret.length() &&
           refreshToken.length();
  }
};

namespace settings {
void load(Settings& s);
void save(const Settings& s);
// Strava may hand back a new refresh token; keep the latest one.
void saveRefreshToken(const String& token);
// From the home-network settings page.
void saveGoalAndTz(int goalMiles, const String& tz);
// Starts a Wi-Fi access point with a setup page. Never returns: reboots after saving.
[[noreturn]] void runSetupPortal(const Settings& current);
}  // namespace settings
