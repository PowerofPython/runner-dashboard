#include "webui.h"

#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>

#include "config.h"

static WebServer server(80);
static Settings* cfg = nullptr;
static std::function<String()> statusLines;
static std::function<void()> onSaved;
static bool started = false;

static String escape(const String& in) {
  String out;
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

static String page(const String& notice, bool isError) {
  String h =
      "<!doctype html><html><head><meta charset='utf-8'>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<title>Runner's clock</title><style>"
      "body{font-family:sans-serif;max-width:420px;margin:24px auto;padding:0 16px;color:#222}"
      "label{display:block;margin:14px 0;font-size:14px}"
      "input{display:block;width:100%;box-sizing:border-box;padding:8px;margin-top:4px;font-size:18px}"
      "button{padding:10px 18px;font-size:16px;margin-top:6px}"
      ".note{padding:8px 12px;border-radius:6px;background:#e7f4e4}.err{background:#fbe9e7}"
      ".status{color:#555;font-size:14px;line-height:1.6}small{color:#666}"
      "</style></head><body><h2>Runner's clock</h2>";
  if (notice.length()) {
    h += "<p class='note";
    h += isError ? " err" : "";
    h += "'>";
    h += escape(notice);
    h += "</p>";
  }
  h += "<p class='status'>";
  h += statusLines ? statusLines() : String();
  h += "</p><form method='post' action='/save'>"
       "<label>Yearly goal (miles)<input type='number' name='goal' min='1' max='20000' required value='";
  h += String(cfg->goalMiles);
  h += "'></label><label>Time zone (POSIX TZ)<input type='text' name='tz' maxlength='64' value='";
  h += escape(cfg->tz);
  h += "'><small>US Eastern is EST5EDT,M3.2.0,M11.1.0 &middot; Central CST6CDT,M3.2.0,M11.1.0 "
       "&middot; Mountain MST7MDT,M3.2.0,M11.1.0 &middot; Pacific PST8PDT,M3.2.0,M11.1.0</small>"
       "</label><button type='submit'>Save</button></form></body></html>";
  return h;
}

static bool validTz(const String& tz) {
  if (!tz.length() || tz.length() > 64) return false;
  for (char c : tz) {
    if (c < 0x21 || c > 0x7e) return false;  // printable ASCII, no spaces
  }
  return true;
}

static void handleSave() {
  long goal = server.arg("goal").toInt();
  String tz = server.arg("tz");
  tz.trim();
  if (goal < 1 || goal > 20000) {
    server.send(400, "text/html", page("Enter a goal between 1 and 20,000 miles.", true));
    return;
  }
  if (!validTz(tz)) {
    server.send(400, "text/html", page("That time zone doesn't look right. Try one of the examples.", true));
    return;
  }

  bool tzChanged = tz != cfg->tz;
  cfg->goalMiles = (int)goal;
  cfg->tz = tz;
  settings::saveGoalAndTz(cfg->goalMiles, cfg->tz);
  if (tzChanged) {
    setenv("TZ", cfg->tz.c_str(), 1);
    tzset();
  }
  Serial.printf("Settings page: goal %d mi, tz %s\n", cfg->goalMiles, cfg->tz.c_str());

  // Redirect first so a refresh doesn't resubmit, then redraw (takes a few seconds).
  server.sendHeader("Location", "/?saved=1");
  server.send(303);
  if (onSaved) onSaved();
}

void webui::begin(Settings& c, std::function<String()> status, std::function<void()> saved) {
  cfg = &c;
  statusLines = std::move(status);
  onSaved = std::move(saved);

  if (MDNS.begin(MDNS_HOSTNAME)) MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, []() {
    bool saved = server.hasArg("saved");
    server.send(200, "text/html", page(saved ? "Saved. The screen is updating." : "", false));
  });
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
  server.begin();
  started = true;
  Serial.printf("Settings page: http://%s.local/ or http://%s/\n", MDNS_HOSTNAME,
                WiFi.localIP().toString().c_str());
}

void webui::handle() {
  if (started) server.handleClient();
}
