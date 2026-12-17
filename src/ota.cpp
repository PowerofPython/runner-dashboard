#include "ota.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <WiFiClientSecure.h>

#include "certs.h"
#include "config.h"
#include "screen.h"

// "1.2.3" -> 1002003 (each part 0..999; anything else is treated as invalid)
[[maybe_unused]] static long versionNumber(const char* v) {
  int a = 0, b = 0, c = 0;
  if (v && *v == 'v') v++;
  if (!v || sscanf(v, "%d.%d.%d", &a, &b, &c) < 1) return -1;
  if (a < 0 || b < 0 || c < 0 || a > 999 || b > 999 || c > 999) return -1;
  return a * 1000000L + b * 1000L + c;
}

#ifdef OTA_REPO
// Only install images published as this repo's own release assets, e.g.
// https://github.com/<owner>/<repo>/releases/download/v1.2.3/firmware.bin
// (GitHub then redirects to its asset host, which the CA bundle covers).
[[maybe_unused]] static bool trustedBinUrl(const String& url) {
  static const char* prefix = "https://github.com/" OTA_REPO "/releases/download/v";
  return url.startsWith(prefix) && url.endsWith("/firmware.bin") && url.indexOf("..") < 0 &&
         url.indexOf('?') < 0 && url.indexOf('#') < 0 && url.indexOf('@') < 0;
}
#endif

bool ota::checkAndUpdate() {
#ifndef OTA_MANIFEST_URL
  Serial.println("OTA: disabled (built without OTA_REPO)");
  return false;
#else
  WiFiClientSecure client;
  client.setCACert(ROOT_CA_BUNDLE);

  // 1. Read the manifest from the latest release (GitHub redirects to its asset host).
  String latest, binUrl;
  {
    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(15000);
    if (!http.begin(client, OTA_MANIFEST_URL)) return false;
    int code = http.GET();
    if (code != 200) {
      Serial.printf("OTA: manifest HTTP %d\n", code);
      http.end();
      return false;
    }
    JsonDocument doc;
    DeserializationError e = deserializeJson(doc, http.getString());
    http.end();
    if (e) {
      Serial.printf("OTA: bad manifest (%s)\n", e.c_str());
      return false;
    }
    latest = doc["version"] | "";
    binUrl = doc["url"] | "";
  }

  long have = versionNumber(FIRMWARE_VERSION);
  long want = versionNumber(latest.c_str());
  Serial.printf("OTA: running %s, latest %s\n", FIRMWARE_VERSION, latest.c_str());
  if (want <= have) return false;
  if (!trustedBinUrl(binUrl)) {
    Serial.println("OTA: refusing firmware URL outside this repo's releases");
    return false;
  }

  // 2. Download and flash into the spare app slot; the running slot stays intact
  //    until the new image has been written and verified.
  screen::showMessage("Updating...", "Installing version " + latest, "This takes about a minute.");
  httpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  httpUpdate.rebootOnUpdate(true);
  t_httpUpdate_return r = httpUpdate.update(client, binUrl);
  if (r == HTTP_UPDATE_FAILED) {
    Serial.printf("OTA: failed (%d) %s\n", httpUpdate.getLastError(),
                  httpUpdate.getLastErrorString().c_str());
  }
  // On success the board reboots inside update().
  return true;
#endif
}
