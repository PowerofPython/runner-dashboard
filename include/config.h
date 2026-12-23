#pragma once

// ---- Display wiring: Waveshare Universal e-Paper Driver HAT -> ESP32 DevKit ----
// VCC -> 3V3, GND -> GND, DIN -> GPIO23, CLK -> GPIO18 (hardware SPI), PWR -> GPIO21
#define EPD_CS   5
#define EPD_DC   17
#define EPD_RST  16
#define EPD_BUSY 4
// Newer driver HATs (rev 2.3+) have a PWR pin that switches the panel's power.
// The firmware drives it high. Set to -1 if PWR is wired straight to 3V3 or absent.
#define EPD_PWR  21

// ---- Setup mode ----
// Hold the BOOT button for 3 seconds while the clock is running to reopen the setup page.
// (Not at power-on: GPIO0 low during reset puts the ESP32 into flash-download mode.)
#define SETUP_BUTTON_PIN 0
#define SETUP_HOLD_MS    3000
#define SETUP_AP_NAME    "RunnerClock-Setup"
// The setup network gets a fresh random WPA2 password each time, shown on the screen,
// and closes (restarts the clock) if nothing is saved within this many minutes.
#define SETUP_TIMEOUT_MIN 10

// ---- Settings page on the home Wi-Fi: http://runner-clock.local ----
#define MDNS_HOSTNAME    "runner-clock"

// ---- Picture beside the miles (uploaded on the settings page) ----
// Fills the gap between "1,234.5 mi" and the right margin.
#define PICTURE_W 200
#define PICTURE_H 140

// ---- Timing ----
#define POLL_INTERVAL_MIN          15  // how often to ask Strava for new data
#define MAX_HOURS_BETWEEN_REDRAWS  6   // redraw at least this often, even with no new runs
#define OTA_CHECK_INTERVAL_HOURS   24
#define ROLLBACK_DEADLINE_MIN      15  // a new update must get online within this, or roll back

// ---- Defaults (changeable on the setup page) ----
#define DEFAULT_TZ          "EST5EDT,M3.2.0,M11.1.0"  // POSIX TZ string, US Eastern
#define DEFAULT_GOAL_MILES  1000

#define NTP_SERVER_1 "pool.ntp.org"
#define NTP_SERVER_2 "time.nist.gov"

// ---- Over-the-air updates ----
// OTA_REPO ("owner/name") is filled in at build time by scripts/build_info.py.
// Clocks read the newest GitHub release's manifest.json (built by .github/workflows/release.yml).
#ifdef OTA_REPO
#define OTA_MANIFEST_URL \
  "https://github.com/" OTA_REPO "/releases/latest/download/manifest.json"
#endif
