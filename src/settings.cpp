#include "settings.h"

#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

#if __has_include("secrets.h")
#include "secrets.h"
#define HAVE_DEV_SECRETS 1
#else
#define HAVE_DEV_SECRETS 0
#endif

static const char* NS = "clock";

void settings::load(Settings& s) {
  Preferences p;
  p.begin(NS, true);
  s.wifiSsid = p.getString("ssid", "");
  s.wifiPass = p.getString("pass", "");
  s.clientId = p.getString("cid", "");
  s.clientSecret = p.getString("csecret", "");
  s.refreshToken = p.getString("rtoken", "");
  s.tz = p.getString("tz", DEFAULT_TZ);
  // Clocks set up before goals had a period only stored "goal": miles per year.
  int amount = p.getInt("goal", 0);
  goal::make(p.getUChar("gperiod", amount > 0 ? (int)GoalPeriod::Year : 0),
             p.getUChar("gunit", 0), amount, s.goal);
  p.end();

#if HAVE_DEV_SECRETS
  if (!s.wifiSsid.length()) s.wifiSsid = SECRET_WIFI_SSID;
  if (!s.wifiPass.length()) s.wifiPass = SECRET_WIFI_PASS;
  if (!s.clientId.length()) s.clientId = SECRET_STRAVA_CLIENT_ID;
  if (!s.clientSecret.length()) s.clientSecret = SECRET_STRAVA_CLIENT_SECRET;
  if (!s.refreshToken.length()) s.refreshToken = SECRET_STRAVA_REFRESH_TOKEN;
#endif
}

static void putGoal(Preferences& p, const Goal& g) {
  p.putInt("goal", g.amount);
  p.putUChar("gperiod", (uint8_t)g.period);
  p.putUChar("gunit", (uint8_t)g.unit);
}

void settings::save(const Settings& s) {
  Preferences p;
  p.begin(NS, false);
  p.putString("ssid", s.wifiSsid);
  p.putString("pass", s.wifiPass);
  p.putString("cid", s.clientId);
  p.putString("csecret", s.clientSecret);
  p.putString("rtoken", s.refreshToken);
  p.putString("tz", s.tz);
  putGoal(p, s.goal);
  p.end();
}

void settings::saveRefreshToken(const String& token) {
  Preferences p;
  p.begin(NS, false);
  p.putString("rtoken", token);
  p.end();
}

void settings::saveGoalAndTz(const Goal& goal, const String& tz) {
  Preferences p;
  p.begin(NS, false);
  putGoal(p, goal);
  p.putString("tz", tz);
  p.end();
}

// ---------------- Setup portal ----------------

static String htmlEscape(const String& in) {
  String out;
  out.reserve(in.length() + 8);
  for (char c : in) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
  return out;
}

static String field(const char* label, const char* name, const String& value,
                    const char* type = "text", const char* hint = "") {
  String h = "<label>";
  h += label;
  h += "<input type='";
  h += type;
  h += "' name='";
  h += name;
  h += "' value='";
  h += htmlEscape(value);
  h += "' placeholder='";
  h += hint;
  h += "'></label>";
  return h;
}

static String pageHtml(const Settings& s) {
  String h =
      "<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<title>Runner's clock setup</title><style>"
      "body{font-family:sans-serif;max-width:420px;margin:24px auto;padding:0 16px}"
      "label{display:block;margin:12px 0;font-size:14px}"
      "input{display:block;width:100%;box-sizing:border-box;padding:8px;margin-top:4px;font-size:16px}"
      "button{padding:10px 18px;font-size:16px;margin-top:8px}small{color:#666}"
      "</style></head><body><h2>Runner's clock setup</h2><form method='post' action='/save'>";
  h += field("Wi-Fi name", "ssid", s.wifiSsid);
  h += field("Wi-Fi password", "pass", "", "password", s.wifiPass.length() ? "(unchanged)" : "");
  h += field("Strava client ID", "cid", s.clientId);
  h += field("Strava client secret", "csecret", "", "password",
             s.clientSecret.length() ? "(unchanged)" : "");
  h += field("Strava refresh token", "rtoken", "", "password",
             s.refreshToken.length() ? "(unchanged)" : "");
  h += field("Time zone (POSIX TZ)", "tz", s.tz);
  h += "<small>Leave a password field empty to keep the saved value. Once the clock is on your "
       "Wi-Fi, add a goal or a picture at http://" MDNS_HOSTNAME ".local</small><br>"
       "<button type='submit'>Save and restart</button></form></body></html>";
  return h;
}

String settings::startSetupAp() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);  // radio on first: esp_random() is only truly random with RF enabled
  delay(100);
  // 10 characters from an alphabet without look-alikes (0/o, 1/l/i): about 49 bits.
  static const char alphabet[] = "abcdefghjkmnpqrstuvwxyz23456789";
  String pass;
  for (int i = 0; i < 10; i++) pass += alphabet[esp_random() % (sizeof(alphabet) - 1)];
  WiFi.softAP(SETUP_AP_NAME, pass.c_str());
  delay(200);
  Serial.printf("Setup portal on '%s' at %s (password shown on screen)\n", SETUP_AP_NAME,
                WiFi.softAPIP().toString().c_str());
  return pass;
}

void settings::runSetupPortal(const Settings& current) {
  static Settings s;
  s = current;
  static WebServer server(80);
  static DNSServer dns;

  dns.start(53, "*", WiFi.softAPIP());  // captive portal: any hostname -> this page

  auto keepIfBlank = [](const String& incoming, const String& saved) {
    return incoming.length() ? incoming : saved;
  };

  server.on("/save", HTTP_POST, [&]() {
    s.wifiSsid = server.arg("ssid");
    s.wifiPass = keepIfBlank(server.arg("pass"), s.wifiPass);
    s.clientId = server.arg("cid");
    s.clientSecret = keepIfBlank(server.arg("csecret"), s.clientSecret);
    s.refreshToken = keepIfBlank(server.arg("rtoken"), s.refreshToken);
    s.tz = server.arg("tz").length() ? server.arg("tz") : String(DEFAULT_TZ);

    if (!s.complete()) {
      server.send(400, "text/html",
                  "<p>Wi-Fi name and all three Strava fields are needed. "
                  "<a href='/'>Go back</a></p>");
      return;
    }
    settings::save(s);
    server.send(200, "text/html", "<p>Saved. The clock is restarting.</p>");
    delay(1000);
    ESP.restart();
  });
  server.onNotFound([&]() { server.send(200, "text/html", pageHtml(s)); });
  server.begin();

  const unsigned long started = millis();
  for (;;) {
    dns.processNextRequest();
    server.handleClient();
    if (millis() - started > SETUP_TIMEOUT_MIN * 60UL * 1000UL) {
      Serial.println("Setup timed out; restarting");
      ESP.restart();
    }
    delay(2);
  }
}
