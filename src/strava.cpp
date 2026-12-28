#include "strava.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#include "certs.h"

// Strava is moving the API to a new host, available from 2027-01-04. The new base has
// no /api/v3 path, so the same paths ("/athlete", ...) work under either base. No removal
// date has been announced for the old base, so it stays as the fallback. OAuth stays on
// www.strava.com: the docs give no new host for /oauth/token.
static const char* API_NEW = "https://api-v3.strava.com";
static const char* API_OLD = "https://www.strava.com/api/v3";
static const char* TOKEN_URL = "https://www.strava.com/oauth/token";
// While on the old base, give the new one another try this often.
static const unsigned long NEW_HOST_RETRY_MS = 6UL * 60 * 60 * 1000;

static const int JSON_ERROR = -1000;  // clear of HTTPClient's own negative error codes

static String urlEncode(const String& in) {
  static const char* hex = "0123456789ABCDEF";
  String out;
  for (unsigned char c : in) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += (char)c;
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}

// Makes one HTTPS request to Strava and parses the JSON body (optionally filtered,
// to keep memory use small). Returns the HTTP status, or a negative value on failure.
static int request(const String& url, const String& bearer, const String* form,
                   JsonDocument& out, JsonDocument* filter, String& err) {
  WiFiClientSecure client;
  client.setCACert(ROOT_CA_BUNDLE);
  HTTPClient http;
  http.useHTTP10(true);  // no chunked encoding, so the JSON can be streamed
  http.setTimeout(15000);
  if (!http.begin(client, url)) {
    err = "connect failed";
    return -1;
  }
  if (bearer.length()) http.addHeader("Authorization", "Bearer " + bearer);

  int code;
  if (form) {
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    code = http.POST(*form);
  } else {
    code = http.GET();
  }

  // Log the path only, never the form body (it holds the client secret).
  String path = url.substring(url.indexOf('/', 8));
  if (code != 200) {
    err = path + " -> HTTP " + code;
    if (code > 0) err += " " + http.getString().substring(0, 100);
    http.end();
    return code;
  }

  DeserializationError e =
      filter ? deserializeJson(out, http.getStream(), DeserializationOption::Filter(*filter))
             : deserializeJson(out, http.getStream());
  http.end();
  if (e) {
    err = path + " JSON: " + e.c_str();
    return JSON_ERROR;
  }
  return code;
}

bool StravaClient::ensureToken() {
  if (accessToken_.length() && (long)(millis() - tokenExpiresMs_) < 0) return true;

  String form = "client_id=" + urlEncode(s_.clientId) +
                "&client_secret=" + urlEncode(s_.clientSecret) +
                "&grant_type=refresh_token&refresh_token=" + urlEncode(s_.refreshToken);
  JsonDocument filter;
  filter["access_token"] = true;
  filter["refresh_token"] = true;
  filter["expires_in"] = true;
  JsonDocument doc;
  if (request(TOKEN_URL, "", &form, doc, &filter, err_) != 200) {
    accessToken_ = "";
    return false;
  }

  accessToken_ = doc["access_token"] | "";
  long expiresIn = doc["expires_in"] | 3600L;
  // Refresh 5 minutes early.
  tokenExpiresMs_ = millis() + (unsigned long)max(expiresIn - 300L, 60L) * 1000UL;

  String rt = doc["refresh_token"] | "";
  if (rt.length() && rt != s_.refreshToken) {
    s_.refreshToken = rt;
    settings::saveRefreshToken(rt);
    Serial.println("Strava: saved new refresh token");
  }
  return accessToken_.length() > 0;
}

// True when the host itself looks unusable (DNS, TCP or TLS failure, or no such path),
// as opposed to an answer from Strava such as 401 or 429.
static bool hostUnusable(int code) {
  return (code < 0 && code != JSON_ERROR) || code == 404;
}

int StravaClient::api(const String& path, JsonDocument& out, JsonDocument* filter) {
  if (useOldHost_ && millis() - oldHostSinceMs_ >= NEW_HOST_RETRY_MS) useOldHost_ = false;

  for (int attempt = 0; attempt < 2; attempt++) {
    const char* base = useOldHost_ ? API_OLD : API_NEW;
    int code = request(String(base) + path, accessToken_, nullptr, out, filter, err_);
    if (!hostUnusable(code) || attempt == 1) return code;

    useOldHost_ = !useOldHost_;
    if (useOldHost_) oldHostSinceMs_ = millis();
    Serial.printf("Strava: %s failed (%d), trying %s\n", base, code,
                  useOldHost_ ? API_OLD : API_NEW);
  }
  return -1;  // not reached
}

static bool isRun(const char* sportType) {
  return sportType && (!strcmp(sportType, "Run") || !strcmp(sportType, "TrailRun") ||
                       !strcmp(sportType, "VirtualRun"));
}

// Adds up the runs since the start of this month and of this week. False means "try again
// later"; a lasting problem (no activity permission) returns true and leaves recentKnown false.
bool StravaClient::fetchMonthAndWeek(RunStats& r) {
  struct tm now;
  if (!getLocalTime(&now, 5000)) {
    err_ = "the time isn't set yet";
    return false;
  }
  const time_t month = goal::periodStart(GoalPeriod::Month, now);
  const time_t week = goal::periodStart(GoalPeriod::Week, now);
  // Runs are sorted into periods by their own local date. Ask from a day early, in case one
  // was recorded in another time zone.
  char monthStart[11], weekStart[11];  // YYYY-MM-DD
  struct tm t;
  strftime(monthStart, sizeof(monthStart), "%Y-%m-%d", localtime_r(&month, &t));
  strftime(weekStart, sizeof(weekStart), "%Y-%m-%d", localtime_r(&week, &t));
  const long long after = (long long)min(month, week) - 24 * 60 * 60;
  const int perPage = 50, maxPages = 6;

  JsonDocument filter;
  JsonObject f = filter[0].to<JsonObject>();
  f["sport_type"] = true;
  f["distance"] = true;
  f["total_elevation_gain"] = true;
  f["start_date_local"] = true;

  double monthMeters = 0, monthElev = 0, weekMeters = 0, weekElev = 0;
  for (int pageNo = 1; pageNo <= maxPages; pageNo++) {
    char path[80];
    snprintf(path, sizeof(path), "/athlete/activities?after=%lld&per_page=%d&page=%d", after,
             perPage, pageNo);
    JsonDocument doc;
    int code = api(path, doc, &filter);
    if (code == 401 || code == 403) {
      Serial.println("Strava: no monthly or weekly totals (" + err_ + ")");
      return true;
    }
    if (code != 200) return false;
    JsonArray list = doc.as<JsonArray>();
    for (JsonObject a : list) {
      if (!isRun(a["sport_type"])) continue;
      const char* date = a["start_date_local"] | "";
      double meters = a["distance"] | 0.0;
      double elev = a["total_elevation_gain"] | 0.0;
      if (strncmp(date, monthStart, 10) >= 0) {
        monthMeters += meters;
        monthElev += elev;
      }
      if (strncmp(date, weekStart, 10) >= 0) {
        weekMeters += meters;
        weekElev += elev;
      }
    }
    if ((int)list.size() < perPage) break;
  }
  r.recentKnown = true;
  r.monthMeters = monthMeters;
  r.monthElevMeters = monthElev;
  r.weekMeters = weekMeters;
  r.weekElevMeters = weekElev;
  return true;
}

bool StravaClient::fetch(RunStats& out) {
  if (!ensureToken()) return false;

  auto fail = [&](int code) {
    if (code == 401) accessToken_ = "";  // force a token refresh next time
    return false;
  };

  if (!athleteId_) {
    JsonDocument filter;
    filter["id"] = true;
    JsonDocument doc;
    int code = api("/athlete", doc, &filter);
    if (code != 200) return fail(code);
    athleteId_ = doc["id"].as<uint64_t>();
  }

  RunStats r;

  {
    char path[48];
    snprintf(path, sizeof(path), "/athletes/%llu/stats", (unsigned long long)athleteId_);
    JsonDocument filter;
    for (const char* k : {"ytd_run_totals", "recent_run_totals"}) {
      filter[k]["count"] = true;
      filter[k]["distance"] = true;
      filter[k]["moving_time"] = true;
      filter[k]["elevation_gain"] = true;
    }
    JsonDocument doc;
    int code = api(path, doc, &filter);
    if (code != 200) return fail(code);

    JsonObject ytd = doc["ytd_run_totals"];
    r.ytdMeters = ytd["distance"] | 0.0;
    r.ytdElevMeters = ytd["elevation_gain"] | 0.0;
    r.ytdCount = ytd["count"] | 0;
    r.ytdMovingSec = ytd["moving_time"] | 0L;
    r.recentMeters = doc["recent_run_totals"]["distance"] | 0.0;
  }

  {
    JsonDocument filter;
    JsonObject f = filter[0].to<JsonObject>();
    f["id"] = true;
    f["sport_type"] = true;
    f["distance"] = true;
    f["total_elevation_gain"] = true;
    f["moving_time"] = true;
    f["start_date_local"] = true;
    JsonDocument doc;
    int code = api("/athlete/activities?per_page=10", doc, &filter);
    if (code != 200) {
      // The yearly totals are the point of the clock, so still show them. The stats call
      // above just worked with this token, so a 401 here means the sign-in lacked the
      // activity permission (re-run tools/strava_auth.py with both boxes ticked).
      Serial.println("Strava: no latest run (" + err_ + ")");
      doc.clear();
    }

    for (JsonObject a : doc.as<JsonArray>()) {  // newest first
      if (!isRun(a["sport_type"])) continue;
      r.hasLastRun = true;
      r.lastRunId = a["id"].as<uint64_t>();
      r.lastRunMeters = a["distance"] | 0.0;
      r.lastRunElevMeters = a["total_elevation_gain"] | 0.0;
      r.lastRunMovingSec = a["moving_time"] | 0L;
      strlcpy(r.lastRunDate, a["start_date_local"] | "", sizeof(r.lastRunDate));
      break;
    }
  }

  if (!fetchMonthAndWeek(r)) return false;

  out = r;
  err_ = "";
  return true;
}
