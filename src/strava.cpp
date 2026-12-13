#include "strava.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#include "certs.h"

static const char* API = "https://www.strava.com/api/v3";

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
    return -2;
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
  if (request("https://www.strava.com/oauth/token", "", &form, doc, &filter, err_) != 200) {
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

static bool isRun(const char* sportType) {
  return sportType && (!strcmp(sportType, "Run") || !strcmp(sportType, "TrailRun") ||
                       !strcmp(sportType, "VirtualRun"));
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
    int code = request(String(API) + "/athlete", accessToken_, nullptr, doc, &filter, err_);
    if (code != 200) return fail(code);
    athleteId_ = doc["id"].as<uint64_t>();
  }

  RunStats r;

  {
    char url[96];
    snprintf(url, sizeof(url), "%s/athletes/%llu/stats", API, (unsigned long long)athleteId_);
    JsonDocument filter;
    for (const char* k : {"ytd_run_totals", "recent_run_totals"}) {
      filter[k]["count"] = true;
      filter[k]["distance"] = true;
      filter[k]["moving_time"] = true;
      filter[k]["elevation_gain"] = true;
    }
    JsonDocument doc;
    int code = request(url, accessToken_, nullptr, doc, &filter, err_);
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
    int code = request(String(API) + "/athlete/activities?per_page=10", accessToken_, nullptr,
                       doc, &filter, err_);
    if (code != 200) return fail(code);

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

  out = r;
  err_ = "";
  return true;
}
