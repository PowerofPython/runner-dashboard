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
  // This week's or month's runs, only fetched when the goal needs them (goalPeriod says
  // which). Stays None if the runs couldn't be read.
  GoalPeriod goalPeriod = GoalPeriod::None;
  double goalMeters = 0;
  double goalElevMeters = 0;

  bool sameAs(const RunStats& o) const {
    return ytdCount == o.ytdCount && lastRunId == o.lastRunId &&
           (long)ytdMeters == (long)o.ytdMeters && (long)recentMeters == (long)o.recentMeters &&
           (long)ytdElevMeters == (long)o.ytdElevMeters && goalPeriod == o.goalPeriod &&
           (long)goalMeters == (long)o.goalMeters &&
           (long)goalElevMeters == (long)o.goalElevMeters;
  }
};

class StravaClient {
 public:
  explicit StravaClient(Settings& s) : s_(s) {}
  bool fetch(RunStats& out);
  const String& lastError() const { return err_; }

 private:
  bool ensureToken();
  bool fetchPeriod(GoalPeriod period, RunStats& r);
  int api(const String& path, JsonDocument& out, JsonDocument* filter);
  Settings& s_;
  String accessToken_;
  unsigned long tokenExpiresMs_ = 0;
  uint64_t athleteId_ = 0;
  String err_;
  bool useOldHost_ = false;  // new API host failed; using www.strava.com/api/v3
  unsigned long oldHostSinceMs_ = 0;
};
