// Runner's clock: shows year-to-date running stats from Strava on a 7.5" e-paper panel.

#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

#include "config.h"
#include "ota.h"
#include "picture.h"
#include "screen.h"
#include "settings.h"
#include "strava.h"
#include "webui.h"

static Settings cfg;

// Survives ESP.restart() (not a power cut): asks the next boot to open setup.
static const uint32_t SETUP_MAGIC = 0x5E7A9C01;
RTC_NOINIT_ATTR static uint32_t setupRequested;
static StravaClient* strava = nullptr;

static RunStats shown;
static bool haveShown = false;
static unsigned long lastDrawMs = 0;
static int lastDrawYday = -1;
static unsigned long lastPollMs = 0;
static unsigned long lastOtaMs = 0;
static bool firstPoll = true;
static bool showingError = false;
static bool redrawWanted = false;  // the goal or time zone changed

static const unsigned long MINUTE = 60UL * 1000UL;
static const unsigned long HOUR = 60UL * MINUTE;

// Plain-language reason for a failed connection, for the serial log and the error screen.
static const char* wifiProblem(wl_status_t st) {
  switch (st) {
    case WL_NO_SSID_AVAIL: return "network not found (check the name; it must be 2.4 GHz)";
    case WL_CONNECT_FAILED: return "wrong password or the router refused it";
    case WL_CONNECTION_LOST: return "connection lost";
    case WL_DISCONNECTED: return "no answer from the router (password or signal)";
    default: return "couldn't connect";
  }
}

static bool connectWiFi(unsigned long timeoutMs = 20000) {
  if (WiFi.status() == WL_CONNECTED) return true;
  WiFi.setHostname(MDNS_HOSTNAME);  // must come before mode()/begin()
  WiFi.mode(WIFI_STA);
  WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) delay(250);
  wl_status_t st = WiFi.status();
  Serial.printf("Wi-Fi: %s\n", st == WL_CONNECTED ? "connected" : wifiProblem(st));
  return st == WL_CONNECTED;
}

static void draw(const RunStats& r);

static String statusLines() {
  String s;
  if (haveShown) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%.1f mi this year, %d runs", shown.ytdMeters / 1609.344,
             shown.ytdCount);
    s += buf;
    s += "<br>Screen last drawn " + String((millis() - lastDrawMs) / MINUTE) + " min ago<br>";
  } else {
    s += "Waiting for the first Strava sync<br>";
  }
  s += "Firmware " FIRMWARE_VERSION;
  return s;
}

static void startWebUiOnce() {
  static bool started = false;
  if (started || WiFi.status() != WL_CONNECTED) return;
  started = true;
  webui::begin(cfg, statusLines, [](bool refetch) {
    if (refetch) redrawWanted = true;  // loop() asks Strava now, so the new goal starts current
    else if (haveShown) draw(shown);
  });
}

[[noreturn]] static void enterSetup() {
  String pass = settings::startSetupAp();
  screen::showSetup(SETUP_AP_NAME, pass, SETUP_TIMEOUT_MIN);
  settings::runSetupPortal(cfg);  // reboots when saved or timed out
}

static void showError(const String& title, const String& detail) {
  // Keep the last good stats on screen; only show errors before we have any.
  if (haveShown || showingError) return;
  screen::showMessage(title, detail, "Hold BOOT for 3 seconds to change settings.");
  showingError = true;
}

static void draw(const RunStats& r) {
  screen::showStats(r, cfg.goal);
  shown = r;
  haveShown = true;
  showingError = false;
  lastDrawMs = millis();
  struct tm now;
  lastDrawYday = getLocalTime(&now, 0) ? now.tm_yday : -1;
}

static bool dayChangedSinceDraw() {
  struct tm now;
  return getLocalTime(&now, 0) && lastDrawYday >= 0 && now.tm_yday != lastDrawYday;
}

static void poll() {
  const bool force = redrawWanted;
  redrawWanted = false;
  if (!connectWiFi()) {
    if (force && haveShown) draw(shown);
    showError("No Wi-Fi", "\"" + cfg.wifiSsid + "\": " + wifiProblem(WiFi.status()));
    return;
  }

  RunStats r;
  if (!strava->fetch(r)) {
    Serial.println("Strava: " + strava->lastError());
    if (force && haveShown) draw(shown);
    showError("Strava problem", strava->lastError().substring(0, 60));
    return;
  }
  ota::markHealthy();  // reached Strava: this firmware works

  bool stale = millis() - lastDrawMs >= MAX_HOURS_BETWEEN_REDRAWS * HOUR;
  if (force || !haveShown || !r.sameAs(shown) || stale || dayChangedSinceDraw()) {
    Serial.printf("Drawing: %.1f mi, %d runs\n", r.ytdMeters / 1609.344, r.ytdCount);
    draw(r);
  }
}

void setup() {
  Serial.begin(115200);
  Serial.printf("\nRunner's clock %s\n", FIRMWARE_VERSION);
  pinMode(SETUP_BUTTON_PIN, INPUT_PULLUP);

  screen::begin();
  ota::beginHealthCheck();
  settings::load(cfg);
  picture::load();

  bool wantSetup = setupRequested == SETUP_MAGIC;
  setupRequested = 0;
  if (!cfg.complete() || wantSetup) {
    if (wantSetup) ota::markHealthy();  // someone chose setup; don't roll back under them
    enterSetup();
  }

  setenv("TZ", cfg.tz.c_str(), 1);
  tzset();
  strava = new StravaClient(cfg);

  if (connectWiFi()) {
    configTzTime(cfg.tz.c_str(), NTP_SERVER_1, NTP_SERVER_2);
    struct tm now;
    getLocalTime(&now, 10000);  // wait up to 10 s for the clock to sync
    ota::checkAndUpdate();      // reboots if a newer release was installed
    startWebUiOnce();
  }
  lastOtaMs = millis();
}

// Holding BOOT for SETUP_HOLD_MS reopens the setup page (Wi-Fi and Strava details).
static void checkSetupButton() {
  static unsigned long pressedSince = 0;
  if (digitalRead(SETUP_BUTTON_PIN) == HIGH) {
    pressedSince = 0;
    return;
  }
  if (!pressedSince) pressedSince = millis();
  if (millis() - pressedSince < SETUP_HOLD_MS) return;
  // Restart straight into setup rather than starting it here: the home-network settings
  // page already holds port 80 (and the station connection), which the setup page needs.
  Serial.println("BOOT held: restarting into setup");
  setupRequested = SETUP_MAGIC;
  ESP.restart();
}

void loop() {
  checkSetupButton();
  ota::checkHealthDeadline();
  unsigned long nowMs = millis();

  if (firstPoll || redrawWanted || nowMs - lastPollMs >= POLL_INTERVAL_MIN * MINUTE) {
    firstPoll = false;
    lastPollMs = nowMs;
    poll();
    startWebUiOnce();  // in case Wi-Fi only came up now
  }

  if (nowMs - lastOtaMs >= OTA_CHECK_INTERVAL_HOURS * HOUR) {
    lastOtaMs = nowMs;
    if (connectWiFi() && ota::checkAndUpdate() && haveShown) draw(shown);
  }

  webui::handle();
  delay(5);
}
