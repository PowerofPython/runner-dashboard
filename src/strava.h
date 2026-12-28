#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "settings.h"

struct RunStats {
  // Year to date (Strava resets these on Jan 1 in the athlete's time zone)
  double ytdMeters = 0;
  double ytdElevMeters = 0;
  int ytdCount = 0;
  long ytdMovingSec = 0;
  // Last 4 weeks
  double recentMeters = 0;
  // Most recent run
  bool hasLastRun = false;
  uint64_t lastRunId = 0;
  double lastRunMeters = 0;
  double lastRunElevMeters = 0;
  long lastRunMovingSec = 0;
  char lastRunDate[11] = "";  // YYYY-MM-DD, athlete's local date
  // Runs since the start of this month and this week (Monday), local time. Not known if the
  // sign-in lacks the activity permission.
  bool recentKnown = false;
  double monthMeters = 0;
  double monthElevMeters = 0;
  double weekMeters = 0;
  double weekElevMeters = 0;

  bool sameAs(const RunStats& o) const {
    return ytdCount == o.ytdCount && lastRunId == o.lastRunId &&
           (long)ytdMeters == (long)o.ytdMeters && (long)recentMeters == (long)o.recentMeters &&
           (long)ytdElevMeters == (long)o.ytdElevMeters && recentKnown == o.recentKnown &&
           (long)monthMeters == (long)o.monthMeters &&
           (long)monthElevMeters == (long)o.monthElevMeters &&
           (long)weekMeters == (long)o.weekMeters &&
           (long)weekElevMeters == (long)o.weekElevMeters;
  }
};

class StravaClient {
 public:
  explicit StravaClient(Settings& s) : s_(s) {}
  bool fetch(RunStats& out);
  const String& lastError() const { return err_; }

 private:
  bool ensureToken();
  bool fetchMonthAndWeek(RunStats& r);
  int api(const String& path, JsonDocument& out, JsonDocument* filter);
  Settings& s_;
  String accessToken_;
  unsigned long tokenExpiresMs_ = 0;
  uint64_t athleteId_ = 0;
  String err_;
  bool useOldHost_ = false;  // new API host failed; using www.strava.com/api/v3
  unsigned long oldHostSinceMs_ = 0;
};
