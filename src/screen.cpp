#include "screen.h"

#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <GxEPD2_BW.h>
#include <time.h>

#include "config.h"
#include "picture.h"

// Waveshare 7.5" V2 (800x480). Full-height buffer (48 KB) fits easily in ESP32 RAM.
static GxEPD2_BW<GxEPD2_750_T7, GxEPD2_750_T7::HEIGHT> display(
    GxEPD2_750_T7(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));

static const int W = 800;
static const int M = 40;  // side margin

static const double METERS_PER_MILE = 1609.344;
static const double FEET_PER_METER = 3.28084;

void screen::begin() {
#if EPD_PWR >= 0
  // Switch the panel's power on (the HAT's PWR pin drives a load switch, not the panel itself).
  pinMode(EPD_PWR, OUTPUT);
  digitalWrite(EPD_PWR, HIGH);
  delay(10);
#endif
  // 2 ms reset pulse suits Waveshare's driver boards.
  display.init(115200, true, 2, false);
  display.setRotation(0);
  display.setTextColor(GxEPD_BLACK);
}

// "1284.6" -> "1,284.6"
static String withCommas(double v, int decimals) {
  char buf[32];
  snprintf(buf, sizeof(buf), "%.*f", decimals, v);
  String s(buf);
  int dot = s.indexOf('.');
  int end = dot < 0 ? s.length() : dot;
  for (int i = end - 3; i > 0; i -= 3) s = s.substring(0, i) + "," + s.substring(i);
  return s;
}

static int16_t textWidth(const String& s) {
  int16_t x1, y1;
  uint16_t w, h;
  display.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  return w + x1;
}

static void printAt(int x, int y, const String& s) {
  display.setCursor(x, y);
  display.print(s);
}

static void printRight(int xRight, int y, const String& s) {
  printAt(xRight - textWidth(s), y, s);
}

static String formatPace(long movingSec, double meters) {
  if (meters < 100 || movingSec <= 0) return "";
  long secPerMile = lround(movingSec / (meters / METERS_PER_MILE));
  char buf[16];
  snprintf(buf, sizeof(buf), "%ld:%02ld/mi", secPerMile / 60, secPerMile % 60);
  return buf;
}

// newlib's strftime has no "%-d", so build "Sat Dec 12" by hand.
static String dayLabel(const struct tm* t) {
  char buf[16];
  strftime(buf, sizeof(buf), "%a %b ", t);
  return String(buf) + t->tm_mday;
}

// "2026-12-12" -> "Sat Dec 12"
static String formatRunDate(const char* ymd) {
  struct tm t = {};
  if (sscanf(ymd, "%d-%d-%d", &t.tm_year, &t.tm_mon, &t.tm_mday) != 3) return "";
  t.tm_year -= 1900;
  t.tm_mon -= 1;
  t.tm_hour = 12;
  mktime(&t);  // fills in tm_wday
  return dayLabel(&t);
}

// Goal progress bar and the line under it.
static void drawGoal(const RunStats& r, const Goal& goal) {
  const bool feet = goal.unit == GoalUnit::Feet;
  const bool year = goal.period == GoalPeriod::Year;
  const char* unit = feet ? " ft" : " mi";
  const char* when = year ? "this year" : goal.period == GoalPeriod::Month ? "this month" : "this week";

  const int barY = 228, barH = 28, barW = W - 2 * M;
  display.drawRect(M, barY, barW, barH, GxEPD_BLACK);
  display.drawRect(M + 1, barY + 1, barW - 2, barH - 2, GxEPD_BLACK);
  display.setFont(&FreeSans12pt7b);

  String target = withCommas(goal.amount, 0) + unit + " goal " + when;
  if (!year && !r.recentKnown) {  // those runs couldn't be read
    printAt(M, 288, target);
    printRight(W - M, 288, "Waiting for Strava");
    return;
  }

  const bool month = goal.period == GoalPeriod::Month;
  double done = feet ? (year ? r.ytdElevMeters : month ? r.monthElevMeters : r.weekElevMeters) * FEET_PER_METER
                     : (year ? r.ytdMeters : month ? r.monthMeters : r.weekMeters) / METERS_PER_MILE;
  double frac = done / goal.amount;
  int fillW = (int)((barW - 8) * min(frac, 1.0));
  if (fillW > 0) display.fillRect(M + 4, barY + 4, fillW, barH - 8, GxEPD_BLACK);
  printAt(M, 288, String((int)(frac * 100)) + "% of " + target);

  double left = goal.amount - done;
  int decimals = !feet && fabs(left) < 10 ? 1 : 0;  // "0.4 mi to go", not "0 mi to go"
  if (left > 0) printRight(W - M, 288, withCommas(left, decimals) + unit + " to go");
  else printRight(W - M, 288, "Goal smashed! +" + withCommas(-left, decimals) + unit);
}

static void drawStats(const RunStats& r, const Goal& goal, const struct tm* now) {
  // The big number is this month's miles. If the month's runs couldn't be read it falls back
  // to the year's, and the third column to the last 4 weeks.
  const bool yearOnTop = !r.recentKnown;
  const double yearMiles = r.ytdMeters / METERS_PER_MILE;
  const double miles = yearOnTop ? yearMiles : r.monthMeters / METERS_PER_MILE;
  char buf[48];

  // Header
  display.setFont(&FreeSansBold12pt7b);
  display.setTextSize(1);
  if (!yearOnTop && !now) strlcpy(buf, "MILES THIS MONTH", sizeof(buf));
  else if (!yearOnTop) {
    strftime(buf, sizeof(buf), "%B MILES", now);
    for (char* c = buf; *c; c++) *c = toupper(*c);
  } else if (now) snprintf(buf, sizeof(buf), "%d MILES", now->tm_year + 1900);
  else strlcpy(buf, "MILES THIS YEAR", sizeof(buf));
  printAt(M, 52, buf);
  if (now) {
    display.setFont(&FreeSans12pt7b);
    printRight(W - M, 52, dayLabel(now));
  }
  display.fillRect(M, 66, W - 2 * M, 3, GxEPD_BLACK);

  // Big number (Adafruit fonts scale by whole pixels, so this is chunky on purpose).
  // Without a goal it is centred in the space the bar leaves, and larger if it fits.
  const bool hasGoal = goal.active();
  const int picX = W - M - PICTURE_W, picY = hasGoal ? 78 : 118;
  const String big = withCommas(miles, 1);
  int bigSize = 3, bigY = hasGoal ? 195 : 238;  // baseline
  display.setFont(&FreeSans12pt7b);
  const int miW = 12 + textWidth("mi");
  display.setFont(&FreeSansBold24pt7b);
  if (!hasGoal && !picture::bitmap()) {
    display.setTextSize(4);
    if (M - 8 + textWidth(big) + miW <= W - M) {
      bigSize = 4;
      bigY = 255;
    }
  }
  display.setTextSize(bigSize);
  const int bigX = M - 2 * bigSize;
  printAt(bigX, bigY, big);
  int bigRight = bigX + textWidth(big);
  display.setTextSize(1);
  display.setFont(&FreeSans12pt7b);
  printAt(bigRight + 12, bigY, "mi");

  // Uploaded picture, right of the miles. Skipped if the number ever needs the room (10,000+).
  if (picture::bitmap() && bigRight + miW + 8 <= picX) {
    display.drawBitmap(picX, picY, picture::bitmap(), PICTURE_W, PICTURE_H, GxEPD_BLACK);
  }

  if (hasGoal) drawGoal(r, goal);

  // Three stat columns
  display.drawFastHLine(M, 306, W - 2 * M, GxEPD_BLACK);
  const int colX[3] = {M, 330, 540};
  display.drawFastVLine(colX[1] - 20, 318, 82, GxEPD_BLACK);
  display.drawFastVLine(colX[2] - 20, 318, 82, GxEPD_BLACK);

  display.setFont(&FreeSans12pt7b);
  // These are the year's totals, so say so under a month's number.
  String suffix;
  if (!yearOnTop) suffix = now ? " in " + String(now->tm_year + 1900) : String(" this year");
  printAt(colX[0], 342, "Climbed" + suffix);
  printAt(colX[1], 342, "Runs" + suffix);
  printAt(colX[2], 342, yearOnTop ? String("Last 4 weeks") : "Miles" + suffix);

  display.setFont(&FreeSansBold24pt7b);
  printAt(colX[0], 392, withCommas(r.ytdElevMeters * FEET_PER_METER, 0) + " ft");
  printAt(colX[1], 392, String(r.ytdCount));
  // Tenths, like the big number. "9,999.9 mi" just reaches the right margin.
  printAt(colX[2], 392, withCommas(yearOnTop ? r.recentMeters / METERS_PER_MILE : yearMiles, 1) + " mi");

  // Last run + sync time
  display.drawFastHLine(M, 412, W - 2 * M, GxEPD_BLACK);
  display.setFont(&FreeSans12pt7b);
  if (r.hasLastRun) {
    String line = "Last run: " + withCommas(r.lastRunMeters / METERS_PER_MILE, 1) + " mi, " +
                  withCommas(r.lastRunElevMeters * FEET_PER_METER, 0) + " ft";
    String pace = formatPace(r.lastRunMovingSec, r.lastRunMeters);
    if (pace.length()) line += ", " + pace;
    String day = formatRunDate(r.lastRunDate);
    if (day.length()) line += ", " + day;
    printAt(M, 445, line);
  }
  if (now) {
    display.setFont(&FreeSans9pt7b);
    int h12 = now->tm_hour % 12 ? now->tm_hour % 12 : 12;
    snprintf(buf, sizeof(buf), "Updated %d:%02d %s", h12, now->tm_min,
             now->tm_hour < 12 ? "AM" : "PM");
    printRight(W - M, 466, buf);
  }

  // Firmware version, tiny, bottom left. The built-in 5x7 font is placed by its top edge,
  // so 460 lines its feet up with the "Updated" baseline at 466.
  display.setFont(nullptr);
  printAt(M, 460, "v" FIRMWARE_VERSION);
}

void screen::showStats(const RunStats& r, const Goal& goal) {
  struct tm now;
  bool haveTime = getLocalTime(&now, 0);
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    drawStats(r, goal, haveTime ? &now : nullptr);
  } while (display.nextPage());
  display.hibernate();  // panel holds the image with no power
}

void screen::showSetup(const char* apName, const String& password, int timeoutMin) {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.setTextSize(1);
    display.setFont(&FreeSansBold24pt7b);
    printAt(M, 90, "Setup");
    display.setFont(&FreeSans12pt7b);
    printAt(M, 150, String("1. On your phone, join Wi-Fi \"") + apName + "\"");
    printAt(M, 190, "    with this password:");
    display.setFont(&FreeSansBold24pt7b);
    printAt(M + 30, 260, password);
    display.setFont(&FreeSans12pt7b);
    printAt(M, 330, "2. The setup page opens. If not, go to http://192.168.4.1");
    printAt(M, 370, "3. Fill it in and tap Save and restart.");
    display.setFont(&FreeSans9pt7b);
    printAt(M, 440, "Setup closes after " + String(timeoutMin) +
                        " minutes. Hold BOOT for 3 seconds to open it again.");
  } while (display.nextPage());
  display.hibernate();
}

void screen::showMessage(const String& title, const String& line1, const String& line2) {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.setTextSize(1);
    display.setFont(&FreeSansBold24pt7b);
    printAt(M, 180, title);
    display.setFont(&FreeSans12pt7b);
    printAt(M, 240, line1);
    if (line2.length()) printAt(M, 280, line2);
  } while (display.nextPage());
  display.hibernate();
}
