#pragma once
// OPTIONAL, for your own dev builds only. Copy to include/secrets.h (git-ignored).
// Values here pre-fill any setting that hasn't been saved on the device yet,
// so you can skip the setup page while testing at your desk.
//
// Never put these in a build you publish: release firmware is public and generic,
// and each clock keeps its own Wi-Fi and Strava details in flash (entered on the setup page).

#define SECRET_WIFI_SSID            "your-wifi"
#define SECRET_WIFI_PASS            "your-wifi-password"
#define SECRET_STRAVA_CLIENT_ID     "12345"
#define SECRET_STRAVA_CLIENT_SECRET "abcdef..."
#define SECRET_STRAVA_REFRESH_TOKEN "abcdef..."
