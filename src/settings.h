#pragma once
#include <Arduino.h>
#include "config.h"
#include "goal.h"

// Per-clock settings, kept in flash (NVS) so the published firmware holds no secrets.
struct Settings {
  String wifiSsid;
  String wifiPass;
  String clientId;
  String clientSecret;
  String refreshToken;
  String tz = DEFAULT_TZ;
  Goal goal;  // none unless set on the settings page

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
void saveGoalAndTz(const Goal& goal, const String& tz);
// Starts the setup Wi-Fi access point with a new random WPA2 password and returns it
// (to show on the screen). Then call runSetupPortal().
String startSetupAp();
// Serves the setup page on that access point. Never returns: reboots after saving, or
// after SETUP_TIMEOUT_MIN minutes with nothing saved.
[[noreturn]] void runSetupPortal(const Settings& current);
}  // namespace settings
