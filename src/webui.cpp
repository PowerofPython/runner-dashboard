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
static String formToken;            // random per boot; must come back with every save
static unsigned long lastSaveMs = 0;
static const unsigned long MIN_SAVE_GAP_MS = 10000;  // limits redraws (panel wear, blocking)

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
  h += "</p><form method='post' action='/save'><input type='hidden' name='t' value='";
  h += formToken;
  h += "'>"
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

// The request must come from this clock's own page: its Origin (or Referer) must name this
// device, and it must carry the per-boot form token. Stops other web pages opened on the
// home network from changing settings behind someone's back (CSRF).
// Requests must address this device by name or IP. Blocks DNS-rebinding pages, which
// could otherwise read the form token through a hostname they control.
static bool hostIsUs() {
  String host = server.hostHeader();
  int colon = host.indexOf(':');
  if (colon >= 0) host = host.substring(0, colon);
  host.toLowerCase();
  return host == MDNS_HOSTNAME ".local" || host == WiFi.localIP().toString();
}

static bool fromOwnPage() {
  if (!hostIsUs() || server.arg("t") != formToken) return false;
  String origin = server.header("Origin");
  if (!origin.length()) {
    origin = server.header("Referer");
    int slash = origin.indexOf('/', 8);  // keep scheme://host[:port]
    if (slash > 0) origin = origin.substring(0, slash);
  }
  if (!origin.length()) return true;  // token matched; some browsers send neither header
  String ip = "http://" + WiFi.localIP().toString();
  return origin == "http://" MDNS_HOSTNAME ".local" || origin == ip;
}

static void handleSave() {
  if (!fromOwnPage()) {
    server.send(403, "text/html", page("That save didn't come from this page. Reload and try again.", true));
    return;
  }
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
  if (!tzChanged && goal == cfg->goalMiles) {
    server.sendHeader("Location", "/?saved=1");  // nothing to do: no flash write, no redraw
    server.send(303);
    return;
  }
  if (lastSaveMs && millis() - lastSaveMs < MIN_SAVE_GAP_MS) {
    server.send(429, "text/html", page("The screen is still updating. Try again in a few seconds.", true));
    return;
  }
  lastSaveMs = millis();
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

  char tok[17];
  snprintf(tok, sizeof(tok), "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
  formToken = tok;
  static const char* headerKeys[] = {"Origin", "Referer"};
  server.collectHeaders(headerKeys, 2);

  if (MDNS.begin(MDNS_HOSTNAME)) MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, []() {
    if (!hostIsUs()) {
      server.send(421, "text/plain", "Use http://" MDNS_HOSTNAME ".local/");
      return;
    }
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
